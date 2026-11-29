// RosXingMa - shape-code IME for ReactOS
// SPDX-License-Identifier: MIT

#include <roxingma/shape_table.hpp>

#include <algorithm>
#include <cstring>

namespace roxingma {
namespace {

using shape_dat::Code;
using shape_dat::Entry;
using shape_dat::Header;
using shape_dat::LexCode;
using shape_dat::LexEntry;

// Read a record with bounds checking. All multi-record offsets use 64-bit
// arithmetic at the call site so a 32-bit file cannot wrap past the end.
template <typename T>
bool read_record(std::string_view blob, std::uint64_t offset, T& out) {
    if (offset > blob.size()) return false;
    if (static_cast<std::uint64_t>(sizeof(T)) > blob.size() - offset) return false;
    std::memcpy(&out, blob.data() + offset, sizeof(T));
    return true;
}

// NUL-terminated string inside the pool. Both the offset and the terminator
// must fall within the declared pool, not merely within the whole blob.
bool pool_string(std::string_view blob, std::uint64_t pool_off,
                 std::uint64_t pool_size, std::uint32_t offset,
                 std::string_view& out) {
    if (pool_off > blob.size() || pool_size > blob.size() - pool_off) return false;
    if (offset >= pool_size) return false;
    const std::uint64_t begin = pool_off + offset;
    const std::uint64_t limit = pool_off + pool_size;
    const std::uint64_t rel_end = blob.find('\0', static_cast<std::size_t>(begin));
    if (rel_end == std::string_view::npos || rel_end >= limit) return false;
    out = std::string_view(blob.data() + begin,
                           static_cast<std::size_t>(rel_end - begin));
    return true;
}

// Strict UTF-8 validation: rejects overlong forms, surrogates, out-of-range
// code points and truncated sequences. Same rules as the framework decoder.
bool valid_utf8(std::string_view s) noexcept {
    std::size_t i = 0;
    while (i < s.size()) {
        const auto b0 = static_cast<unsigned char>(s[i]);
        std::size_t length = 0;
        std::uint32_t value = 0;
        if (b0 < 0x80) {
            length = 1;
            value = b0;
        } else if ((b0 & 0xE0) == 0xC0) {
            length = 2;
            value = b0 & 0x1Fu;
        } else if ((b0 & 0xF0) == 0xE0) {
            length = 3;
            value = b0 & 0x0Fu;
        } else if ((b0 & 0xF8) == 0xF0) {
            length = 4;
            value = b0 & 0x07u;
        } else {
            return false;
        }
        if (length > s.size() - i) return false;
        for (std::size_t k = 1; k < length; ++k) {
            const auto b = static_cast<unsigned char>(s[i + k]);
            if ((b & 0xC0) != 0x80) return false;
            value = (value << 6) | (b & 0x3Fu);
        }
        if ((length == 2 && value < 0x80) ||
            (length == 3 && value < 0x800) ||
            (length == 4 && value < 0x10000) ||
            value > 0x10FFFF || (value >= 0xD800 && value <= 0xDFFF)) {
            return false;
        }
        i += length;
    }
    return true;
}

bool valid_rank(std::uint32_t rank) noexcept {
    // UNIFIED-DAT-FORMAT §5: any rank >= 1 is legal; kUnknownRank is handled
    // separately by callers as the "no frequency order" sentinel.
    return rank >= 1;
}

bool all_alphabet(std::string_view code, std::string_view alphabet) noexcept {
    if (code.empty()) return false;
    for (const char c : code) {
        if (alphabet.find(c) == std::string_view::npos) return false;
    }
    return true;
}

}  // namespace

void ShapeTable::clear() noexcept {
    entries_.clear();
    codes_.clear();
    word_entries_.clear();
    word_codes_.clear();
    name_.clear();
    alphabet_.clear();
    max_code_len_ = 0;
    auto_commit_ = 0;
    blob_.clear();
}

std::size_t ShapeTable::load_dat(std::string_view bytes) {
    clear();
    // P3 lifecycle fix: own the bytes. Every EntryView/WordView below is a
    // view into blob_, so a table shared with sessions stays valid even after
    // ShapeStore swaps in a new generation.
    if (!bytes.empty()) blob_.assign(bytes.data(), bytes.size());
    bytes = std::string_view(blob_);

    Header header{};
    if (!read_record(bytes, 0, header)) return 0;
    if (std::memcmp(header.magic, shape_dat::kMagic, sizeof(shape_dat::kMagic)) != 0) {
        return 0;
    }
    if (header.version != shape_dat::kVersion || header.flags != 0) return 0;
    if (header.entry_size != sizeof(Entry) || header.code_size != sizeof(Code)) return 0;
    if (header.max_code_len < 1 || header.max_code_len > 8) return 0;
    if (header.auto_commit > 2) return 0;
    if (header.reserved[0] != 0 || header.reserved[1] != 0) return 0;

    // 64-bit offset chain: four tables butt against each other, no gaps.
    const auto u = [](std::uint32_t v) { return static_cast<std::uint64_t>(v); };
    const std::uint64_t entry_end = u(header.entry_table_off) +
                                    u(header.entry_count) * u(header.entry_size);
    const std::uint64_t code_end = u(header.code_table_off) +
                                   u(header.code_count) * u(header.code_size);
    const std::uint64_t lex_entry_end = u(header.lex_entry_table_off) +
                                        u(header.lex_entry_count) * u(header.entry_size);
    const std::uint64_t lex_code_end = u(header.lex_code_table_off) +
                                       u(header.lex_code_count) * u(header.code_size);
    const std::uint64_t pool_end = u(header.pool_off) + u(header.pool_size);

    if (header.entry_table_off != sizeof(Header)) return 0;
    if (header.code_table_off != entry_end) return 0;
    if (header.lex_entry_table_off != code_end) return 0;
    if (header.lex_code_table_off != lex_entry_end) return 0;
    if (header.pool_off != lex_code_end) return 0;
    if (pool_end > bytes.size()) return 0;
    if (header.pool_size == 0) return 0;

    const std::uint64_t pool_off = header.pool_off;
    const std::uint64_t pool_size = header.pool_size;

    std::string_view name_sv;
    if (!pool_string(bytes, pool_off, pool_size, header.name_off, name_sv) ||
        name_sv.empty() || !valid_utf8(name_sv)) {
        return 0;
    }
    std::string_view alphabet_sv;
    if (!pool_string(bytes, pool_off, pool_size, header.alphabet_off, alphabet_sv) ||
        alphabet_sv.empty()) {
        return 0;
    }
    for (const char c : alphabet_sv) {
        if (c < 'a' || c > 'z') return 0;
    }
    if (header.source_off != 0) {
        std::string_view source_sv;
        if (!pool_string(bytes, pool_off, pool_size, header.source_off, source_sv)) return 0;
    }

    // Single-character/code table.
    std::vector<EntryView> loaded_entries;
    loaded_entries.reserve(header.entry_count);
    for (std::uint32_t i = 0; i < header.entry_count; ++i) {
        Entry entry{};
        const std::uint64_t offset = entry_end -
            u(header.entry_count) * u(header.entry_size) +
            u(i) * u(header.entry_size);
        if (!read_record(bytes, offset, entry)) return 0;
        if (!valid_rank(entry.rank) && entry.rank != shape_dat::kUnknownRank) return 0;
        if ((entry.flags & ~shape_dat::kShapeFlagsMask) != 0) return 0;
        if (entry.reserved != 0) return 0;
        if (entry.entry_type > 1) return 0;
        if (entry.text_len == 0) return 0;
        std::string_view text_sv;
        if (!pool_string(bytes, pool_off, pool_size, entry.text_off, text_sv)) return 0;
        if (text_sv.size() != entry.text_len || !valid_utf8(text_sv)) return 0;
        loaded_entries.push_back(EntryView{text_sv, entry.rank,
                                           static_cast<std::uint8_t>(entry.flags),
                                           static_cast<std::uint8_t>(entry.entry_type)});
    }

    // Code table: keys strictly ascending, runs tile the entry table exactly.
    std::vector<CodeRecord> loaded_codes;
    loaded_codes.reserve(header.code_count);
    std::uint64_t next_entry = 0;
    std::string_view prev_key;
    const std::uint64_t code_table_off = entry_end;
    for (std::uint32_t i = 0; i < header.code_count; ++i) {
        Code code{};
        const std::uint64_t offset = code_table_off + u(i) * u(header.code_size);
        if (!read_record(bytes, offset, code)) return 0;
        if ((code.flags & ~0x1Fu) != 0) return 0;
        std::string_view key_sv;
        if (!pool_string(bytes, pool_off, pool_size, code.code_off, key_sv)) return 0;
        if (key_sv.size() > header.max_code_len) return 0;
        if (!all_alphabet(key_sv, alphabet_sv)) return 0;
        if (i > 0 && prev_key.compare(key_sv) >= 0) return 0;  // strictly ascending
        if (code.first_entry != next_entry) return 0;
        if (code.entry_count == 0) return 0;
        if (u(code.first_entry) + u(code.entry_count) > u(header.entry_count)) return 0;
        // Entries inside a code run must be sorted by rank, unknown last.
        std::uint32_t prev_rank = 0;
        bool first = true;
        for (std::uint32_t j = 0; j < code.entry_count; ++j) {
            const std::uint32_t idx = code.first_entry + j;
            const std::uint32_t rank = loaded_entries[idx].rank;
            if (!first) {
                const bool prev_unknown = prev_rank == shape_dat::kUnknownRank;
                const bool cur_unknown = rank == shape_dat::kUnknownRank;
                if (prev_unknown && !cur_unknown) return 0;
                if (!prev_unknown && !cur_unknown && rank < prev_rank) return 0;
            }
            prev_rank = rank;
            first = false;
        }
        next_entry += code.entry_count;
        loaded_codes.push_back(CodeRecord{std::string(key_sv),
                                          static_cast<std::size_t>(code.first_entry),
                                          static_cast<std::size_t>(code.entry_count)});
        prev_key = key_sv;
    }
    if (next_entry != header.entry_count) return 0;

    // Word table: validate when declared. A declared-but-corrupt word list
    // must fail at load time; a valid one is retained for engine lookup.
    std::vector<WordView> loaded_word_entries;
    std::vector<CodeRecord> loaded_word_codes;
    if (header.lex_entry_count == 0) {
        if (header.lex_code_count != 0) return 0;
    } else {
        if (header.lex_code_count == 0) return 0;
        std::uint64_t lex_next = 0;
        std::string_view prev_lex_key;
        const std::uint64_t lex_code_base = lex_entry_end;
        for (std::uint32_t i = 0; i < header.lex_code_count; ++i) {
            LexCode key{};
            if (!read_record(bytes, lex_code_base + u(i) * u(header.code_size), key)) return 0;
            if (key.flags != 0) return 0;
            std::string_view key_sv;
            if (!pool_string(bytes, pool_off, pool_size, key.key_off, key_sv)) return 0;
            if (!all_alphabet(key_sv, alphabet_sv)) return 0;
            if (i > 0 && prev_lex_key.compare(key_sv) >= 0) return 0;
            if (key.first_entry != lex_next) return 0;
            if (key.entry_count == 0) return 0;
            if (u(key.first_entry) + u(key.entry_count) > u(header.lex_entry_count)) return 0;
            lex_next += key.entry_count;
            prev_lex_key = key_sv;
        }
        if (lex_next != header.lex_entry_count) return 0;
        loaded_word_entries.reserve(header.lex_entry_count);
        loaded_word_codes.reserve(header.lex_code_count);
        const std::uint64_t lex_entry_base = code_end;
        for (std::uint32_t i = 0; i < header.lex_entry_count; ++i) {
            LexEntry word{};
            if (!read_record(bytes, lex_entry_base + u(i) * u(header.entry_size), word)) return 0;
            if (!valid_rank(word.rank) && word.rank != shape_dat::kUnknownRank) return 0;
            if ((word.flags & ~shape_dat::kShapeFlagsMask) != 0) return 0;
            if (word.reserved_a != 0 || word.reserved_b != 0) return 0;
            if (word.text_len < 2) return 0;
            std::string_view text_sv;
            if (!pool_string(bytes, pool_off, pool_size, word.text_off, text_sv)) return 0;
            if (text_sv.size() != word.text_len || !valid_utf8(text_sv)) return 0;
            loaded_word_entries.push_back(WordView{text_sv, word.rank,
                                                   static_cast<std::uint8_t>(word.flags)});
        }
        for (std::uint32_t i = 0; i < header.lex_code_count; ++i) {
            LexCode key{};
            if (!read_record(bytes, lex_code_base + u(i) * u(header.code_size), key)) return 0;
            std::string_view key_sv;
            if (!pool_string(bytes, pool_off, pool_size, key.key_off, key_sv)) return 0;
            loaded_word_codes.push_back(CodeRecord{std::string(key_sv),
                                                   static_cast<std::size_t>(key.first_entry),
                                                   static_cast<std::size_t>(key.entry_count)});
        }
    }

    entries_ = std::move(loaded_entries);
    codes_ = std::move(loaded_codes);
    word_entries_ = std::move(loaded_word_entries);
    word_codes_ = std::move(loaded_word_codes);
    name_ = std::string(name_sv);
    alphabet_ = std::string(alphabet_sv);
    max_code_len_ = header.max_code_len;
    auto_commit_ = header.auto_commit;
    return entries_.size();
}

std::pair<const ShapeTable::EntryView*, std::size_t> ShapeTable::lookup(
    std::string_view code) const noexcept {
    const auto it = std::lower_bound(
        codes_.begin(), codes_.end(), code,
        [](const CodeRecord& rec, std::string_view key) { return rec.key < key; });
    if (it == codes_.end() || it->key != code) return {nullptr, 0};
    return {entries_.data() + it->first, it->count};
}

bool ShapeTable::is_code(std::string_view code) const noexcept {
    const auto it = std::lower_bound(
        codes_.begin(), codes_.end(), code,
        [](const CodeRecord& rec, std::string_view key) { return rec.key < key; });
    return it != codes_.end() && it->key == code;
}

std::pair<const ShapeTable::WordView*, std::size_t> ShapeTable::lookup_words(
    std::string_view code) const noexcept {
    const auto it = std::lower_bound(
        word_codes_.begin(), word_codes_.end(), code,
        [](const CodeRecord& rec, std::string_view key) { return rec.key < key; });
    if (it == word_codes_.end() || it->key != code) return {nullptr, 0};
    return {word_entries_.data() + it->first, it->count};
}

bool ShapeTable::is_word_code(std::string_view code) const noexcept {
    const auto it = std::lower_bound(
        word_codes_.begin(), word_codes_.end(), code,
        [](const CodeRecord& rec, std::string_view key) { return rec.key < key; });
    return it != word_codes_.end() && it->key == code;
}

bool ShapeTable::is_prefix(std::string_view prefix) const noexcept {
    // Codes are sorted; all codes sharing a prefix form a contiguous range.
    // A linear scan is fine at load time; P2's hot-path index is a later cut.
    for (const CodeRecord& rec : codes_) {
        if (rec.key.size() < prefix.size()) continue;
        if (rec.key.compare(0, prefix.size(), prefix) == 0) return true;
    }
    return false;
}

}  // namespace roxingma
