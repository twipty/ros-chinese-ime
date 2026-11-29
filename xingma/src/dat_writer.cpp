// RosXingMa - shape-code IME for ReactOS
// SPDX-License-Identifier: MIT

#include <roxingma/dat_writer.hpp>
#include <roxingma/shape_dat_format.hpp>

#include <algorithm>
#include <cstring>
#include <map>
#include <set>

namespace roxingma {
namespace tableio {
namespace {

using namespace roxingma::shape_dat;

template <typename T>
void append(std::string& blob, const T& value) {
    blob.append(reinterpret_cast<const char*>(&value), sizeof(T));
}

struct Pool {
    std::string data;
    std::uint32_t add(const std::string& s) {
        const auto off = static_cast<std::uint32_t>(data.size());
        data.append(s);
        data.push_back('\0');
        return off;
    }
};

bool valid_alphabet(const std::string& alphabet) {
    if (alphabet.size() < 2) return false;
    std::set<char> seen;
    for (const char c : alphabet) {
        if (c < 'a' || c > 'z' || !seen.insert(c).second) return false;
    }
    return true;
}

}  // namespace

DatResult build_dat(const std::vector<RawEntry>& entries,
                    const DatOptions& options) {
    DatResult result;
    if (entries.empty()) {
        result.error = "no entries";
        return result;
    }
    if (!valid_alphabet(options.alphabet)) {
        result.error = "invalid alphabet";
        return result;
    }
    if (options.max_code_len < 1 || options.max_code_len > 8 ||
        options.auto_commit > 2) {
        result.error = "invalid header option";
        return result;
    }

    // Normalize here too so callers cannot accidentally emit unsorted keys.
    std::vector<RawEntry> sorted = normalize(entries);
    if (sorted.empty()) {
        result.error = "no entries after normalization";
        return result;
    }

    Pool pool;
    const auto name_off = pool.add(options.name);
    const auto alphabet_off = pool.add(options.alphabet);
    std::uint32_t source_off = 0;
    if (!options.source.empty()) source_off = pool.add(options.source);

    std::string entry_records, code_records, lex_records, lex_code_records;
    std::uint32_t entry_count = 0, code_count = 0;
    std::uint32_t lex_count = 0, lex_code_count = 0;

    // Group by (type, code). std::map keeps keys strictly ascending, which is
    // ShapeTable's load invariant. A code may exist in both tables at once.
    std::map<std::string, std::vector<const RawEntry*>> singles, words;
    for (const auto& entry : sorted) {
        (entry.type == 0 ? singles : words)[entry.code].push_back(&entry);
    }
    for (const auto* groups : {&singles, &words}) {
        const bool is_word = groups == &words;
        for (const auto& [code, group] : *groups) {
            if (code.empty() || code.size() > options.max_code_len) {
                result.error = "invalid code length";
                return result;
            }
            for (const char c : code) {
                if (options.alphabet.find(c) == std::string::npos) {
                    result.error = "code letter outside alphabet";
                    return result;
                }
            }
            const auto first = static_cast<std::uint32_t>(is_word ? lex_count
                                                                  : entry_count);
            const auto group_size = static_cast<std::uint32_t>(group.size());
            for (const auto* entry : group) {
                const std::string text = encode_utf8(entry->text);
                if (is_word && text.size() < 2) {
                    result.error = "word text too short";
                    return result;
                }
                if (!is_word && text.empty()) {
                    result.error = "empty text";
                    return result;
                }
                if (is_word) {
                    append(lex_records, LexEntry{pool.add(text), entry->rank,
                                                 static_cast<std::uint32_t>(text.size()),
                                                 0, 0, entry->flags});
                    ++lex_count;
                } else {
                    append(entry_records, Entry{pool.add(text), entry->rank,
                                                static_cast<std::uint32_t>(text.size()),
                                                0, 0, entry->flags});
                    ++entry_count;
                }
            }
            if (is_word) {
                append(lex_code_records, LexCode{pool.add(code), first, group_size, 0});
                ++lex_code_count;
            } else {
                append(code_records, Code{pool.add(code), first, group_size, 0});
                ++code_count;
            }
        }
    }

    // A word text must be at least 2 code points; ASCII fixtures use two
    // letters, so a 2-byte UTF-8 check matches the loader's byte-length rule.
    Header header{};
    std::memcpy(header.magic, kMagic, sizeof(header.magic));
    header.version = kVersion;
    header.entry_count = entry_count;
    header.code_count = code_count;
    header.lex_entry_count = lex_count;
    header.lex_code_count = lex_code_count;
    header.entry_table_off = sizeof(Header);
    header.code_table_off = header.entry_table_off +
                            static_cast<std::uint32_t>(entry_count * sizeof(Entry));
    header.lex_entry_table_off = header.code_table_off +
                                 static_cast<std::uint32_t>(code_count * sizeof(Code));
    header.lex_code_table_off = header.lex_entry_table_off +
                                static_cast<std::uint32_t>(lex_count * sizeof(LexEntry));
    header.pool_off = header.lex_code_table_off +
                      static_cast<std::uint32_t>(lex_code_count * sizeof(LexCode));
    header.pool_size = static_cast<std::uint32_t>(pool.data.size());
    header.name_off = name_off;
    header.alphabet_off = alphabet_off;
    header.source_off = source_off;
    header.entry_size = sizeof(Entry);
    header.code_size = sizeof(Code);
    header.max_code_len = options.max_code_len;
    header.auto_commit = options.auto_commit;

    std::string blob;
    blob.reserve(header.pool_off + header.pool_size);
    append(blob, header);
    blob += entry_records;
    blob += code_records;
    blob += lex_records;
    blob += lex_code_records;
    blob += pool.data;

    result.bytes = std::move(blob);
    result.ok = true;
    return result;
}

}  // namespace tableio
}  // namespace roxingma
