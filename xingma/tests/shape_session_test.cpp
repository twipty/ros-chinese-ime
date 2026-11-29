// RosXingMa - shape-code IME for ReactOS
// SPDX-License-Identifier: MIT
//
// Host-side session test. All fixtures are self-invented ASCII codes; no real
// code table data is used. The dat builder mirrors make_sample_dat.py.

#include <roxingma/shape_dat_format.hpp>
#include <roxingma/shape_session.hpp>
#include <roxingma/shape_table.hpp>

#include <cstring>
#include <iostream>
#include <string>
#include <string_view>
#include <vector>

using namespace roxingma;
using namespace roxingma::shape_dat;
using imfw::Action;

namespace {

int failures = 0;

void check(bool condition, const char* what) {
    if (!condition) {
        std::cerr << "FAIL: " << what << "\n";
        ++failures;
    }
}

struct Pool {
    std::string data;
    std::uint32_t add(std::string_view s) {
        const auto off = static_cast<std::uint32_t>(data.size());
        data.append(s);
        data.push_back('\0');
        return off;
    }
};

template <typename T>
void append(std::string& blob, const T& value) {
    blob.append(reinterpret_cast<const char*>(&value), sizeof(T));
}

struct Spec {
    std::string code;
    std::string text;
    std::uint32_t rank;
    std::uint32_t flags = 0;
    bool word = false;
};

// Specs must be pre-sorted by code within each of the single/word groups:
// ShapeTable enforces strictly ascending keys on load.
std::string build_dat(std::uint8_t max_len, std::uint8_t auto_commit,
                      const std::vector<Spec>& specs) {
    Pool pool;
    const auto name_off = pool.add("SessionShape");
    const auto alphabet_off = pool.add("abcd");

    struct Group {
        std::string code;
        std::vector<const Spec*> items;
    };
    std::vector<Group> singles, words;
    for (const auto& spec : specs) {
        auto& groups = spec.word ? words : singles;
        if (groups.empty() || groups.back().code != spec.code) {
            groups.push_back(Group{spec.code, {}});
        }
        groups.back().items.push_back(&spec);
    }

    std::string entries, codes, lex_entries, lex_codes;
    std::uint32_t entry_count = 0, code_count = 0;
    std::uint32_t lex_count = 0, lex_code_count = 0;
    for (const auto& group : singles) {
        const auto first = entry_count;
        for (const auto* spec : group.items) {
            const auto off = pool.add(spec->text);
            append(entries, Entry{off, spec->rank,
                                  static_cast<std::uint32_t>(spec->text.size()),
                                  0, 0, spec->flags});
            ++entry_count;
        }
        append(codes, Code{pool.add(group.code), first,
                           static_cast<std::uint32_t>(group.items.size()), 0});
        ++code_count;
    }
    for (const auto& group : words) {
        const auto first = lex_count;
        for (const auto* spec : group.items) {
            const auto off = pool.add(spec->text);
            append(lex_entries, LexEntry{off, spec->rank,
                                         static_cast<std::uint32_t>(spec->text.size()),
                                         0, 0, spec->flags});
            ++lex_count;
        }
        append(lex_codes, LexCode{pool.add(group.code), first,
                                  static_cast<std::uint32_t>(group.items.size()), 0});
        ++lex_code_count;
    }

    Header header{};
    std::memcpy(header.magic, kMagic, sizeof(header.magic));
    header.version = kVersion;
    header.entry_count = entry_count;
    header.code_count = code_count;
    header.lex_entry_count = lex_count;
    header.lex_code_count = lex_code_count;
    header.entry_table_off = sizeof(Header);
    header.code_table_off = header.entry_table_off + entry_count * sizeof(Entry);
    header.lex_entry_table_off = header.code_table_off + code_count * sizeof(Code);
    header.lex_code_table_off = header.lex_entry_table_off + lex_count * sizeof(LexEntry);
    header.pool_off = header.lex_code_table_off + lex_code_count * sizeof(LexCode);
    header.pool_size = static_cast<std::uint32_t>(pool.data.size());
    header.name_off = name_off;
    header.alphabet_off = alphabet_off;
    header.entry_size = sizeof(Entry);
    header.code_size = sizeof(Code);
    header.max_code_len = max_len;
    header.auto_commit = auto_commit;

    std::string blob;
    append(blob, header);
    blob += entries;
    blob += codes;
    blob += lex_entries;
    blob += lex_codes;
    blob += pool.data;
    return blob;
}

const std::vector<Spec> kBasicSpecs = {
    {"a", "T1", 1},
    {"ab", "T2", 2, kFlagTier},
    {"abc", "T3", 3},
    {"abcd", "T1T2", 1, 0, true},
};

void test_prefix_and_word() {
    const std::string dat = build_dat(4, 0, kBasicSpecs);
    ShapeTable table;
    check(table.load_dat(dat) == 3, "basic dat loads 3 single entries");
    check(table.lookup_words("abcd").second == 1, "word table is retained");
    ShapeSession session(&table);

    auto r = session.feed(U'a');
    check(r.action == Action::Absorb, "letter is absorbed");
    check(r.composition == "a", "composition is a");
    check(r.candidates.size() == 1 && r.candidates[0].text == U"T1",
          "short code offers T1");
    check(r.candidates[0].score == 999999, "rank 1 maps to 999999");
    check(r.candidates[0].glyph_visible, "rank-1 entry is visible");
    check(r.segments.size() == 1 && r.segments[0] == "a", "segments hold matched code");

    r = session.feed(U'b');
    check(r.composition == "ab", "composition grows to ab");
    check(r.candidates.size() == 1 && r.candidates[0].text == U"T2",
          "exact ab wins over shorter a");
    check(!r.candidates[0].glyph_visible, "tier bit maps to invisible candidate");

    // "ad" has no exact code: longest matching prefix "a" still offers T1
    // while the composition keeps the full typed string.
    ShapeSession fallback(&table);
    fallback.feed(U'a');
    r = fallback.feed(U'd');
    check(r.composition == "ad", "composition keeps the unmatched letter");
    check(r.candidates.size() == 1 && r.candidates[0].text == U"T1",
          "falls back to the longest exact prefix");
    check(r.segments.size() == 1 && r.segments[0] == "a", "segment is the fallback code");

    ShapeSession word(&table);
    word.feed(U'a');
    word.feed(U'b');
    word.feed(U'c');
    r = word.feed(U'd');
    check(r.composition == "abcd", "word code typed in full");
    check(r.candidates.size() == 1 && r.candidates[0].text == U"T1T2",
          "word code offers the multi-character candidate");
    const auto commit = word.commit_text(r.candidates[0].text);
    check(commit.action == Action::Commit && commit.commit_text == U"T1T2",
          "word commits in full");
    check(word.composition().empty(), "commit clears the composition");
}

void test_visibility_and_rank() {
    // Same code "a" carries a rank-1 visible entry, a composition-only entry
    // and an invisible entry. Only the visible one is offered.
    const std::vector<Spec> specs = {
        {"a", "T1", 1},
        {"a", "T4", 2, kFlagCompositionOnly},
        {"a", "T5", 3, kFlagTier},
        {"ab", "T2", 0xFFFFFFFFu},
    };
    const std::string dat = build_dat(4, 0, specs);
    ShapeTable table;
    check(table.load_dat(dat) == 4, "rank/visibility dat loads");
    ShapeSession session(&table);
    auto r = session.feed(U'a');
    check(r.candidates.size() == 2 && r.candidates[0].text == U"T1",
          "composition-only entry is filtered; invisible entry stays flagged");
    check(r.candidates[1].text == U"T5" && !r.candidates[1].glyph_visible,
          "tier entry remains a candidate with glyph_visible=false");
    check(r.candidates[0].glyph_visible, "visible entry stays visible");
    session.backspace();
    r = session.feed(U'a');
    r = session.feed(U'b');
    check(r.composition == "ab", "backspace then retype reaches ab");
    check(r.candidates.size() == 1 && r.candidates[0].score == 0,
          "unknown rank maps to score 0");
}

void test_auto_commit() {
    // auto_commit=0 never commits.
    {
        const std::string dat = build_dat(4, 0, kBasicSpecs);
        ShapeTable table;
        table.load_dat(dat);
        ShapeSession session(&table);
        check(session.feed(U'a').action == Action::Absorb,
              "auto_commit=0 keeps a unique short candidate");
    }
    // auto_commit=1 commits only at max code length.
    {
        const std::string dat = build_dat(4, 1, kBasicSpecs);
        ShapeTable table;
        table.load_dat(dat);
        ShapeSession session(&table);
        session.feed(U'a');
        session.feed(U'b');
        const auto r = session.feed(U'c');  // exact T3, only 3 of 4 letters
        check(r.action == Action::Absorb, "auto_commit=1 waits at 3/4 letters");
        const auto commit = session.feed(U'd');  // word code, 4/4
        check(commit.action == Action::Commit && commit.commit_text == U"T1T2",
              "auto_commit=1 commits at max length");
        check(session.composition().empty(), "auto-commit clears composition");
    }
    // auto_commit=2 counts visible candidates only: an invisible entry does
    // not block the auto-commit of the single visible one.
    {
        const std::vector<Spec> specs = {
            {"a", "T1", 1},
            {"a", "T2", 2, kFlagTier},
        };
        const std::string dat = build_dat(4, 2, specs);
        ShapeTable table;
        table.load_dat(dat);
        ShapeSession session(&table);
        const auto commit = session.feed(U'a');
        check(commit.action == Action::Commit && commit.commit_text == U"T1",
              "invisible entries do not count towards auto_commit uniqueness");
    }
    // Two visible candidates do block auto-commit at any length.
    {
        const std::vector<Spec> specs = {
            {"a", "T1", 1},
            {"a", "T2", 2},
        };
        const std::string dat = build_dat(4, 2, specs);
        ShapeTable table;
        table.load_dat(dat);
        ShapeSession session(&table);
        check(session.feed(U'a').action == Action::Absorb,
              "auto_commit=2 waits when two visible candidates exist");
    }
}

void test_lifecycle_and_limits() {
    // max_code_len=2 requires a table whose codes all fit in two letters.
    const std::vector<Spec> short_specs = {
        {"a", "T1", 1},
        {"ab", "T2", 2},
    };
    const std::string dat = build_dat(2, 0, short_specs);
    ShapeTable table;
    table.load_dat(dat);
    ShapeSession session(&table);
    session.feed(U'a');
    auto r = session.feed(U'b');
    check(r.composition == "ab", "composition reaches max_code_len=2");
    r = session.feed(U'a');
    check(r.action == Action::Absorb && r.composition == "ab",
          "extra letter absorbed without growing composition");

    r = session.backspace();
    check(r.composition == "a", "backspace removes one letter");
    session.cancel();
    r = session.feed(U'A');
    check(r.composition == "a", "uppercase normalizes to lowercase code");
    r = session.feed(U'b');
    check(r.composition == "ab" && r.candidates[0].text == U"T2",
          "uppercase-normalized code continues to the next letter");

    r = session.commit_raw();
    check(r.action == Action::Commit && r.commit_text == U"ab",
          "raw commit emits typed letters verbatim");
    check(session.composition().empty(), "raw commit clears composition");
    check(session.commit_raw().action == Action::Passthrough,
          "raw commit is a no-op on an empty buffer");

    session.feed(U'a');
    r = session.cancel();
    check(r.action == Action::Absorb && session.composition().empty(),
          "cancel clears the composition");
    session.on_select(false);
    check(session.feed(U'a').action == Action::Passthrough,
          "inactive session passes keys through");
    session.on_select(true);
    check(session.feed(U'a').action == Action::Absorb,
          "on_select(true) reactivates the session");

    ShapeSession no_table(nullptr);
    check(no_table.feed(U'a').action == Action::Passthrough,
          "null table is transparent");
    ShapeTable empty_table;
    ShapeSession empty_session(&empty_table);
    check(empty_session.feed(U'a').action == Action::Passthrough,
          "empty table is transparent");
}

}  // namespace

int main() {
    test_prefix_and_word();
    test_visibility_and_rank();
    test_auto_commit();
    test_lifecycle_and_limits();
    if (failures == 0) std::cout << "shape_session_test: all checks passed\n";
    return failures == 0 ? 0 : 1;
}
