// RosXingMa - shape-code IME for ReactOS
// SPDX-License-Identifier: MIT
//
// Host-side unit test for shape.dat v2 loading and lookup. Zero dependencies:
// fixtures are built in memory from self-invented codes (never real tables).

#include <roxingma/shape_dat_format.hpp>
#include <roxingma/shape_table.hpp>

#include <cstring>
#include <iostream>
#include <string>
#include <string_view>
#include <vector>

using namespace roxingma;
using namespace roxingma::shape_dat;

namespace {

int failures = 0;

void check(bool condition, const char* what) {
    if (!condition) {
        std::cerr << "FAIL: " << what << "\n";
        ++failures;
    }
}

// ---- minimal deterministic dat builder (mirrors make_sample_dat.py) --------

struct Pool {
    std::string data;
    std::uint32_t add(std::string_view s) {
        std::uint32_t off = static_cast<std::uint32_t>(data.size());
        data.append(s);
        data.push_back('\0');
        return off;
    }
};

template <typename T>
void append(std::string& blob, const T& value) {
    const char* bytes = reinterpret_cast<const char*>(&value);
    blob.append(bytes, sizeof(T));
}

std::string build_sample(bool flip_magic = false, bool bad_version = false) {
    Pool pool;
    const std::uint32_t name_off = pool.add("SampleShape");
    const std::uint32_t alphabet_off = pool.add("abcd");

    struct EntrySpec { std::string code, text; std::uint32_t rank, flags; };
    const std::vector<EntrySpec> singles = {
        {"a",   "T1", 1, 0},
        {"ab",  "T2", 2, kFlagTier},
        {"abc", "T3", 3, 0},
    };
    std::string entry_records;
    std::string code_records;
    std::uint32_t first = 0;
    for (const auto& spec : singles) {
        const std::uint32_t text_off = pool.add(spec.text);
        append(entry_records, Entry{text_off, spec.rank,
                                    static_cast<std::uint32_t>(spec.text.size()),
                                    0, 0, spec.flags});
        const std::uint32_t code_off = pool.add(spec.code);
        append(code_records, Code{code_off, first, 1, 0});
        ++first;
    }

    const std::string word_text = "T1T2";
    const std::uint32_t word_text_off = pool.add(word_text);
    const std::uint32_t word_key_off = pool.add("abcd");
    LexEntry lex_entry{word_text_off, 1, static_cast<std::uint32_t>(word_text.size()),
                       0, 0, 0};
    LexCode lex_code{word_key_off, 0, 1, 0};

    Header header{};
    const char* magic = flip_magic ? "ROSPYDAT" : kMagic;
    std::memcpy(header.magic, magic, sizeof(header.magic));
    header.version = bad_version ? 1 : kVersion;
    header.flags = 0;
    header.entry_count = static_cast<std::uint32_t>(singles.size());
    header.code_count = static_cast<std::uint32_t>(singles.size());
    header.lex_entry_count = 1;
    header.lex_code_count = 1;
    header.entry_table_off = sizeof(Header);
    header.code_table_off = header.entry_table_off + header.entry_count * sizeof(Entry);
    header.lex_entry_table_off = header.code_table_off + header.code_count * sizeof(Code);
    header.lex_code_table_off = header.lex_entry_table_off + sizeof(LexEntry);
    header.pool_off = header.lex_code_table_off + sizeof(LexCode);
    header.pool_size = static_cast<std::uint32_t>(pool.data.size());
    header.name_off = name_off;
    header.alphabet_off = alphabet_off;
    header.source_off = 0;
    header.entry_size = sizeof(Entry);
    header.code_size = sizeof(Code);
    header.max_code_len = 4;
    header.auto_commit = 0;
    header.reserved[0] = header.reserved[1] = 0;

    std::string blob;
    append(blob, header);
    blob += entry_records;
    blob += code_records;
    append(blob, lex_entry);
    append(blob, lex_code);
    blob += pool.data;
    return blob;
}

// Flip a 32-bit field in a header copy by byte offset.
std::string with_u32_at(const std::string& src, std::size_t offset, std::uint32_t value) {
    std::string blob = src;
    std::memcpy(blob.data() + offset, &value, sizeof(value));
    return blob;
}

void test_valid_load() {
    const std::string blob = build_sample();
    ShapeTable table;
    const std::size_t count = table.load_dat(blob);
    check(count == 3, "valid sample loads 3 entries");
    check(!table.empty(), "valid sample is not empty");
    check(table.name() == "SampleShape", "name decoded");
    check(table.alphabet() == "abcd", "alphabet decoded");
    check(table.max_code_len() == 4, "max_code_len decoded");
    check(table.auto_commit() == 0, "auto_commit decoded");
    check(table.entry_count() == 3 && table.code_count() == 3, "counts decoded");
}

void test_lookup_and_flags() {
    const std::string blob = build_sample();
    ShapeTable table;
    table.load_dat(blob);

    auto [ptr, n] = table.lookup("a");
    check(n == 1 && ptr != nullptr, "lookup('a') finds one entry");
    if (n == 1) {
        check(ptr[0].text == "T1", "lookup('a') text is T1");
        check(ptr[0].glyph_visible(), "entry a is glyph-visible");
        check(!ptr[0].composition_only(), "entry a is not composition-only");
        check(ptr[0].rank == 1, "entry a rank is 1");
    }

    auto [ptr2, n2] = table.lookup("ab");
    check(n2 == 1 && ptr2 != nullptr, "lookup('ab') finds one entry");
    if (n2 == 1) {
        check(ptr2[0].text == "T2", "lookup('ab') text is T2");
        check(!ptr2[0].glyph_visible(), "entry ab uses tier=1 (needs extra font)");
    }

    check(table.lookup("zzz").second == 0, "lookup of missing code is empty");
    check(table.is_code("abc"), "is_code('abc') true");
    check(!table.is_code("abcd"), "is_code('abcd') false (word code not in single table)");
    check(table.is_prefix("a"), "is_prefix('a') true");
    check(table.is_prefix("abc"), "is_prefix('abc') true (exact counts as prefix)");
    check(table.is_prefix("ab"), "is_prefix('ab') true");
    check(!table.is_prefix("d"), "is_prefix('d') false");
}

void expect_rejected(const std::string& blob, const char* what) {
    ShapeTable table;
    const std::size_t count = table.load_dat(blob);
    check(count == 0 && table.empty(), what);
}

void test_invalid_headers() {
    const std::string good = build_sample();
    expect_rejected(std::string("short"), "short blob rejected");
    expect_rejected(build_sample(true, false), "pinyin magic rejected");
    expect_rejected(build_sample(false, true), "version 1 rejected");
    expect_rejected(with_u32_at(good, 12, 1), "header.flags != 0 rejected");
    expect_rejected(with_u32_at(good, 68, 20), "entry_size 20 rejected");
    expect_rejected(with_u32_at(good, 72, 12), "code_size 12 rejected");
    expect_rejected(with_u32_at(good, 32, 81), "entry_table_off != 80 rejected");
    expect_rejected(with_u32_at(good, 36, 0), "bad code_table_off rejected");
    expect_rejected(with_u32_at(good, 48, 0), "bad pool_off rejected");
    expect_rejected(with_u32_at(good, 52, 9999), "pool_size past EOF rejected");
    expect_rejected(with_u32_at(good, 64, 9999), "name_off past pool rejected");
}

void test_invalid_entries_and_codes() {
    const std::string good = build_sample();
    // Entry 0 sits at offset 80: text_off(0), rank(4), text_len(8), type(12), res(16), flags(20).
    expect_rejected(with_u32_at(good, 80 + 4, 0), "rank 0 rejected");
    expect_rejected(with_u32_at(good, 80 + 16, 1), "entry slot4 reserved != 0 rejected");
    expect_rejected(with_u32_at(good, 80 + 20, 0x4), "reserved flag bit rejected");
    expect_rejected(with_u32_at(good, 80 + 12, 2), "entry_type 2 rejected");
    expect_rejected(with_u32_at(good, 80 + 8, 99), "text_len mismatch rejected");
    // Code table starts at 80 + 3*24 = 152; code 0: code_off(0), first(4), count(8), flags(12).
    expect_rejected(with_u32_at(good, 152 + 4, 1), "bad first_entry rejected");
    expect_rejected(with_u32_at(good, 152 + 8, 0), "zero entry_count rejected");
    expect_rejected(with_u32_at(good, 152 + 12, 0x20), "reserved code flag rejected");
    // max_code_len byte is at header offset 76.
    std::string bad_len = good;
    bad_len[76] = 0;
    expect_rejected(bad_len, "max_code_len 0 rejected");
    bad_len[76] = 9;
    expect_rejected(bad_len, "max_code_len 9 rejected");
    std::string bad_auto = good;
    bad_auto[77] = 3;
    expect_rejected(bad_auto, "auto_commit 3 rejected");
}

void test_unknown_rank_sentinel() {
    std::string blob = build_sample();
    // Known sentinel is legal; entry 0's rank slot is at 84.
    const std::uint32_t sentinel = kUnknownRank;
    std::memcpy(blob.data() + 84, &sentinel, sizeof(sentinel));
    ShapeTable table;
    check(table.load_dat(blob) == 3, "kUnknownRank legal at load time");
    auto [ptr, n] = table.lookup("a");
    check(n == 1 && ptr[0].rank == kUnknownRank, "sentinel rank preserved");
}

}  // namespace

int main() {
    test_valid_load();
    test_lookup_and_flags();
    test_invalid_headers();
    test_invalid_entries_and_codes();
    test_unknown_rank_sentinel();

    if (failures == 0) {
        std::cout << "shape_table_test: all checks passed\n";
        return 0;
    }
    std::cerr << "shape_table_test: " << failures << " failure(s)\n";
    return 1;
}
