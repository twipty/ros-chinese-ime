// RosXingMa - shape-code IME for ReactOS
// SPDX-License-Identifier: MIT

#include <roxingma/sha256.hpp>
#include <roxingma/table_registry.hpp>

#include <cstdio>
#include <string>
#include <vector>

namespace {

int failures = 0;

void check(bool condition, const char* what) {
    if (!condition) {
        std::fprintf(stderr, "FAIL: %s\n", what);
        ++failures;
    }
}

}  // namespace

int main() {
    using namespace roxingma::config;

    check(valid_table_id("shape86-a1b2"), "normal id");
    check(valid_table_id("a"), "single char id");
    check(valid_table_id("a_0-b"), "dash and underscore");
    check(!valid_table_id(""), "empty id");
    check(!valid_table_id("Upper"), "uppercase rejected");
    check(valid_table_id("1abc"), "leading digit allowed per §4.2");
    check(!valid_table_id("has.dot"), "dot rejected");
    check(!valid_table_id(std::string(33, 'a')), "over 32 chars rejected");

    check(slugify("My 86 Table") == "my86table", "slug lowercases");
    check(slugify("86 版") == "table86", "leading digit gets prefix");
    check(valid_table_id(slugify("!!!")), "empty slug fallback is valid");

    check(kWriteOrder.size() == 4, "four write steps");
    check(kWriteOrder[0] == WriteStep::TableFile, "file first");
    check(kWriteOrder[1] == WriteStep::RegistryRecord, "record second");
    check(kWriteOrder[2] == WriteStep::ActiveTable, "active third");
    check(kWriteOrder[3] == WriteStep::Revision, "revision last");

    UserSettings settings;
    settings.active_table = "old";
    settings.revision = 41;
    const auto plan = plan_activation(settings, "new");
    check(plan.active == "new" && plan.revision == 42, "activation advances revision");
    const auto none = plan_activation(settings, "");
    check(none.active.empty() && none.revision == 42, "no-table advances too");

    std::vector<TableRecord> records(3);
    records[0].id = "c";
    records[0].order = 2;
    records[1].id = "a";
    records[1].order = 1;
    records[2].id = "b";
    records[2].order = 1;
    sort_records(records);
    check(records[0].id == "a" && records[1].id == "b" && records[2].id == "c",
          "ordered by order then id");

    check(dat_path("C:\\Users\\me\\AppData\\RosXingMa", "abc") ==
              "C:\\Users\\me\\AppData\\RosXingMa\\tables\\abc.dat",
          "dat path layout");
    check(report_path("appdata", "abc") == "appdata\\reports\\abc.log",
          "report path layout");

    check(roxingma::sha256_hex("") ==
              "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855",
          "sha256 empty vector");
    check(roxingma::sha256_hex("abc") ==
              "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad",
          "sha256 abc vector");

    if (failures == 0) std::printf("table_registry_test: OK\n");
    return failures == 0 ? 0 : 1;
}
