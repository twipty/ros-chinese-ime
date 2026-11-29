// RosXingMa - shape-code IME for ReactOS
// SPDX-License-Identifier: MIT
//
// P3 first cut: host tests for ShapeScheme / ShapeStore / ShapeDatLoader.
// Fixtures are self-invented ASCII placeholder codes, never a real table.

#include <roxingma/dat_writer.hpp>
#include <roxingma/shape_scheme.hpp>
#include <roxingma/shape_session.hpp>
#include <roxingma/shape_store.hpp>
#include <roxingma/table_io.hpp>

#include <imfw/engine.hpp>

#include <cstdint>
#include <iostream>
#include <memory>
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

std::string make_dat(const std::string& name) {
    std::vector<RawEntry> entries = {
        {"a", U"A", 1, 0, 0, 1},
        {"ab", U"B", 2, 0, 0, 2},
        {"abc", U"AB", 3, 1, 0, 3},   // word candidate
        {"xy", U"X", 4, 0, 0, 4},     // widens the alphabet
    };
    DatOptions options;
    options.name = name;
    options.alphabet = "abcxy";
    options.max_code_len = 3;
    options.auto_commit = 0;
    auto result = build_dat(entries, options);
    check(result.ok, "self-invented fixture builds");
    return result.bytes;
}

ShapeDatLoader memory_loader(const MemoryTableSource& source) {
    return ShapeDatLoader(
        [&source](const std::string& path, std::string& bytes) {
            return source.read(path, bytes);
        });
}

void test_scheme_identity_and_keys() {
    ShapeScheme scheme;  // no source => no table
    check(scheme.ui_server_class() == std::wstring(L"RosXingMaUI"),
          "UI server class matches the plan");
    check(scheme.composition_class() == std::wstring(L"RosXingMaComp"),
          "composition class is shape-specific");
    check(scheme.candidate_class() == std::wstring(L"RosXingMaCand"),
          "candidate class is shape-specific");
    check(scheme.toolbar_class() == std::wstring(L"RosXingMaBar"),
          "toolbar class is shape-specific");
    check(scheme.toolbar_label() == std::wstring(L"形"), "toolbar label is 形");
    check(scheme.toolbar_state_label(true) == std::wstring(L"开") &&
              scheme.toolbar_state_label(false) == std::wstring(L"关"),
          "state labels follow the framework split");

    check(scheme.input_char('A') == U'a', "uppercase normalizes to lowercase");
    check(scheme.input_char('a') == U'a', "lowercase stays lowercase");
    check(scheme.input_char(0x0D) == 0, "non-letter vk maps to zero");

    check(!scheme.is_input_char(U'a'), "no table => no keys absorbed");
    check(!scheme.is_input_char(U'z'), "no table => every letter passes through");

    check(scheme.punctuation(U',') == U"，", "comma maps to fullwidth comma");
    check(scheme.punctuation(U'^') == U"……",
          "caret maps to two-code-point ellipsis");
    check(scheme.punctuation(U'a').empty(), "letters have no punctuation form");
    check(!scheme.configure(nullptr), "configure declines until P4 tool exists");
}

void test_scheme_with_table_and_snapshot() {
    MemoryTableSource source;
    TableDescriptor first{"fixture-a", "C:\\fixture-a.dat", 1};
    source.set(first, make_dat("SnapshotA"));
    ShapeStore store(source, memory_loader(source));
    check(store.reload(), "first table loads");
    check(store.current() != nullptr, "store publishes a table");
    check(store.current()->name() == "SnapshotA", "table name is from the dat");

    ShapeScheme scheme(store);
    check(scheme.is_input_char(U'a'), "letter in alphabet is an input char");
    check(scheme.is_input_char(U'x'), "second alphabet letter accepted");
    check(!scheme.is_input_char(U'z'), "letter outside alphabet rejected");
    check(!scheme.is_input_char(U'A'), "uppercase cp is not a code letter");

    auto engine = scheme.create_engine();
    check(engine != nullptr, "engine is created from the store snapshot");
    auto result = engine->feed(U'a');
    check(result.action == Action::Absorb, "a is absorbed mid-composition");
    check(!result.candidates.empty(), "candidates are produced");
    check(result.candidates[0].text == U"A", "first candidate is the fixture");

    // Word candidate from the same table (P2 expose).
    engine->feed(U'b');
    const auto word_result = engine->feed(U'c');
    bool word_found = false;
    for (const auto& candidate : word_result.candidates) {
        if (candidate.text == U"AB") word_found = true;
    }
    check(word_found, "word candidate is present on the full code");

    // Swap the store while the engine is still composing: the session keeps
    // the old snapshot, so its next action remains coherent (no dangling view).
    TableDescriptor second{"fixture-b", "C:\\fixture-b.dat", 2};
    source.set(second, make_dat("SnapshotB"));
    check(store.reload(), "second table loads");
    check(store.current()->name() == "SnapshotB", "store now points at B");
    const auto after_swap = engine->backspace();
    check(after_swap.action == Action::Absorb, "old session still responds");
    auto* session = dynamic_cast<ShapeSession*>(engine.get());
    check(session != nullptr && session->composition() == "ab",
          "old session keeps its composition");

    ShapeScheme scheme_b(store);
    check(scheme_b.is_input_char(U'x'), "new scheme sees new alphabet");
}

void test_store_reload_and_failure() {
    MemoryTableSource source;
    ShapeStore store(source, memory_loader(source));

    check(store.reload(), "no active table is a valid state");
    check(store.current() == nullptr, "store is empty with no source data");

    source.set({"fixture-a", "C:\\fixture-a.dat", 1}, make_dat("TableA"));
    check(store.reload(), "descriptor appears => table loads");
    const auto* first = store.current().get();
    check(first != nullptr && store.current()->name() == "TableA",
          "first generation is active");
    check(store.descriptor().revision == 1, "revision is published");

    check(store.reload(), "unchanged descriptor is a no-op");
    check(store.current().get() == first, "unchanged reload keeps the snapshot");

    // A corrupt new table must not take over from the good one.
    source.set({"fixture-a", "C:\\fixture-a.dat", 2}, "NOT-A-SHAPE-DAT");
    check(!store.reload(), "corrupt table reports failure");
    check(store.current().get() == first, "failed reload keeps the old table");
    check(!store.last_error().empty(), "failure reason is recorded");
    check(store.descriptor().revision == 1, "descriptor is not advanced");

    source.clear();
    check(store.reload(), "removing the active table is not an error");
    check(store.current() == nullptr, "store becomes empty again");

    source.set({"fixture-b", "C:\\fixture-b.dat", 3}, make_dat("TableB"));
    check(store.reload(), "a new table can be activated later");
    check(store.current()->name() == "TableB", "new table is visible");
    check(store.last_error().empty(), "success clears the error");
}

void test_blob_lifetime_after_source_mutated() {
    std::string source_bytes = make_dat("Lifetime");
    ShapeTable table;
    check(table.load_dat(source_bytes) > 0, "table loads from a temp buffer");
    // Overwrite the caller's buffer: views must still point into the table's
    // own copy, not into the source.
    source_bytes.assign(source_bytes.size(), 'X');
    const auto [entries, count] = table.lookup("a");
    check(count == 1 && entries[0].text == "A",
          "views survive mutation of the source buffer");
}

}  // namespace

int main() {
    test_scheme_identity_and_keys();
    test_scheme_with_table_and_snapshot();
    test_store_reload_and_failure();
    test_blob_lifetime_after_source_mutated();
    if (failures != 0) {
        std::cerr << failures << " check(s) failed\n";
        return 1;
    }
    std::cout << "scheme_store_test: all checks passed\n";
    return 0;
}
