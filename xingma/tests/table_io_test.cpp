// RosXingMa - shape-code IME for ReactOS
// SPDX-License-Identifier: MIT
//
// P2 end-to-end test: self-invented CSV/TSV -> deterministic dat v2 ->
// ShapeTable lookup -> ShapeSession commit (including a word candidate).
// No real code table data is embedded.

#include <roxingma/dat_writer.hpp>
#include <roxingma/shape_session.hpp>
#include <roxingma/shape_table.hpp>
#include <roxingma/table_io.hpp>

#include <iostream>
#include <string>
#include <vector>

using namespace roxingma;
using namespace roxingma::tableio;
using imfw::Action;

namespace {

int failures = 0;

void check(bool condition, const char* what) {
    if (!condition) {
        std::cerr << "FAIL: " << what << "\n";
        ++failures;
    }
}

// Self-invented fixture: codes a/ab/abc/abcd, ASCII placeholder texts.
const std::string kCsv =
    "# self-invented fixture, not a real code table\n"
    "code,text,weight,type\n"
    "a,A,1000,single\n"
    "ab,B,999,single\n"
    "abc,C,900,single\n"
    "abcd,AB,500,word\n";

const std::string kTsv =
    "# self-invented fixture\n"
    "a\tA\t1000\n"
    "ab\tB\t999\n"
    "abc\tC\t900\n"
    "abcd\tAB\t500\n";

ParseResult parse_ok(const std::string& text, Format format) {
    ParseOptions options;
    options.name = "FullChain";
    auto result = parse(text, format, options);
    check(result.ok, "fixture parses");
    return result;
}

void test_csv_parse_and_normalize() {
    auto parsed = parse_ok(kCsv, Format::Csv);
    check(parsed.entries.size() == 4, "CSV yields four entries");
    check(parsed.alphabet == "abcd", "alphabet inferred as abcd");
    check(parsed.max_code_len == 4, "max code length inferred as 4");
    check(parsed.rejects.empty(), "comment line and header are not rejects");

    // weight 1000 -> rank 64535; 500 -> rank 65035.
    for (const auto& entry : parsed.entries) {
        if (entry.code == "a") check(entry.rank == 64535, "weight 1000 maps to rank 64535");
        if (entry.code == "abcd") {
            check(entry.type == 1, "explicit word type is honored");
            check(entry.rank == 65035, "weight 500 maps to rank 65035");
        }
    }

    // Duplicate (code,text) keeps the smallest rank regardless of input order.
    const std::string dup =
        "code,text,weight\n"
        "a,A,100\n"
        "a,A,900\n"
        "a,B,50\n"
        "b,B,10\n";
    auto dups = parse_ok(dup, Format::Csv);
    auto normalized = normalize(std::move(dups.entries));
    check(normalized.size() == 3, "duplicate (code,text) is removed");
    check(normalized[0].code == "a" && normalized[0].text == U"A" &&
              normalized[0].rank == 64635,
          "smallest rank wins for the duplicate key");
    check(normalized[0].rank < normalized[1].rank, "normalized entries sort by rank");

    // RFC4180 quoted field with an embedded comma.
    const std::string quoted = "code,text\n\"ab\",\"X,Y\"\n";
    auto q = parse_ok(quoted, Format::Csv);
    check(q.entries.size() == 1 && q.entries[0].text == U"X,Y",
          "quoted field with comma parses as one text");

    // No header: "text,code" order is detected and swapped.
    const std::string swapped = "A,a\nB,ab\n";
    auto s = parse_ok(swapped, Format::Csv);
    check(s.entries.size() == 2 && s.entries[0].code == "a" &&
              s.entries[0].text == U"A",
          "column order is guessed from code shape");
}

void test_tsv_and_rejects() {
    auto parsed = parse_ok(kTsv, Format::Tsv);
    check(parsed.entries.size() == 4, "TSV yields four entries");
    check(parsed.alphabet == "abcd", "TSV alphabet matches CSV");

    // Bad lines are reported, never silently dropped.
    const std::string bad =
        "code,text\n"
        ",A\n"          // empty code
        "b1,B\n"        // non-letter code
        "c,\n"          // empty text
        "d,D\n"
        "e,E\n";        // second valid letter keeps alphabet >= 2
    auto result = parse(bad, Format::Csv, ParseOptions{});
    check(result.ok, "valid rows survive invalid ones");
    check(result.entries.size() == 2 && result.entries[0].code == "d" &&
              result.entries[1].code == "e",
          "only the valid rows are kept");
    check(result.rejects.size() == 3, "three bad lines are reported");

    const std::string none = "code,text\n,B\n";
    auto empty = parse(none, Format::Csv, ParseOptions{});
    check(!empty.ok && empty.error == "no valid entries",
          "zero valid entries rejects the whole file");
}

void test_dat_writer_is_deterministic() {
    auto parsed = parse_ok(kCsv, Format::Csv);
    const auto entries = normalize(std::move(parsed.entries));
    DatOptions options;
    options.name = "FullChain";
    options.alphabet = parsed.alphabet;
    options.max_code_len = parsed.max_code_len;
    const auto first = build_dat(entries, options);
    const auto second = build_dat(entries, options);
    check(first.ok && second.ok, "dat builds succeed");
    check(first.bytes == second.bytes, "two builds are byte-identical");
    check(first.bytes.size() >= 80, "dat contains at least a header");
    check(first.bytes.compare(0, 8, "ROSSHDAT") == 0, "dat magic is ROSSHDAT");
}

void test_full_chain() {
    auto parsed = parse_ok(kCsv, Format::Csv);
    const auto entries = normalize(std::move(parsed.entries));
    DatOptions options;
    options.name = "FullChain";
    options.alphabet = parsed.alphabet;
    options.max_code_len = parsed.max_code_len;
    const auto dat = build_dat(entries, options);
    check(dat.ok, "full-chain dat builds");

    ShapeTable table;
    check(table.load_dat(dat.bytes) == 3, "generated dat loads three single entries");
    check(table.lookup_words("abcd").second == 1, "generated dat carries the word");
    check(table.lookup("a").second == 1 && table.lookup("a").first->text == "A",
          "generated dat is queryable");

    ShapeSession session(&table);
    session.feed(U'a');
    session.feed(U'b');
    session.feed(U'c');
    const auto word = session.feed(U'd');
    check(word.candidates.size() == 1 && word.candidates[0].text == U"AB",
          "full code offers the word candidate");
    const auto commit = session.commit_text(word.candidates[0].text);
    check(commit.action == Action::Commit && commit.commit_text == U"AB",
          "word commits in full on the generated table");
}

}  // namespace

int main() {
    test_csv_parse_and_normalize();
    test_tsv_and_rejects();
    test_dat_writer_is_deterministic();
    test_full_chain();
    if (failures == 0) std::cout << "table_io_test: all checks passed\n";
    return failures == 0 ? 0 : 1;
}
