// RosXingMa - shape-code IME for ReactOS
// SPDX-License-Identifier: MIT

#include <roxingma/data_pack.hpp>
#include <roxingma/sha256.hpp>

#include <cstdio>
#include <string>

namespace {

int failures = 0;

void check(bool condition, const char* what) {
    if (!condition) {
        std::fprintf(stderr, "FAIL: %s\n", what);
        ++failures;
    }
}

std::string sums(const std::string& csv, const std::string& license,
                 const std::string& notice, const std::string& ini) {
    return roxingma::sha256_hex(csv) + "  table.csv\n" +
           roxingma::sha256_hex(license) + "  LICENSE\n" +
           roxingma::sha256_hex(notice) + "  NOTICE.md\n" +
           roxingma::sha256_hex(ini) + "  pack.ini\n";
}

std::string ini_text(const std::string& csv_sha, bool consent = true,
                     const std::string& auto_commit = "1") {
    return "[Pack]\n"
           "FormatVersion = 1\n"
           "PackId = demo-pack\n"
           "PackVersion = 1.0.0\n"
           "DisplayName = Demo\n"
           "[License]\n"
           "License = MIT\n"
           "LicenseFile = LICENSE\n"
           "SourceUrl = https://example.invalid/\n"
           "UpstreamNotice = placeholder notice\n"
           "Redistributable = yes\n"
           "Warranty = none\n"
           "[Table]\n"
           "SourceFormat = csv\n"
           "DataFile = table.csv\n"
           "DataSha256 = " +
           csv_sha + "\n" +
           "EntryCountExpect = 3\n"
           "MaxCodeLen = 4\n"
           "Alphabet = abcdefghijklmnopqrstuvwxy\n" +
           (auto_commit.empty() ? std::string()
                                : "AutoCommit = " + auto_commit + "\n") +
           "[Install]\n" +
           std::string("ConsentRequired = ") + (consent ? "yes" : "no") + "\n";
}

}  // namespace

int main() {
    using roxingma::pack::FileMap;
    using roxingma::pack::PackInfo;
    using roxingma::pack::parse_pack_ini;
    using roxingma::pack::verify_files;

    const std::string csv =
        "code,text,weight,type\naa,甲,100,single\nab,乙,90,single\n"
        "ba,丙,80,word\n";
    const std::string license = "MIT License\n";
    const std::string notice = "third party data\n";
    const std::string ini = ini_text(roxingma::sha256_hex(csv));
    const FileMap files = {{"pack.ini", ini},
                           {"table.csv", csv},
                           {"LICENSE", license},
                           {"NOTICE.md", notice},
                           {"SHA256SUMS", sums(csv, license, notice, ini)}};

    PackInfo info;
    std::string error;
    check(parse_pack_ini(ini, info, &error) && error.empty(),
          "pack.ini parses");
    check(info.pack_id == "demo-pack" && info.license == "MIT" &&
              info.upstream_notice == "placeholder notice" &&
              info.consent_required && info.auto_commit == 1,
          "fields and notice preserved");
    const auto result = verify_files(files, info);
    check(result.ok && result.entry_count == 3, "valid pack verifies");

    PackInfo no_consent;
    check(!parse_pack_ini(ini_text(roxingma::sha256_hex(csv), false),
                          no_consent, &error) &&
              error == "pack.ini consent",
          "consent is mandatory");

    PackInfo no_commit;
    check(!parse_pack_ini(ini_text(roxingma::sha256_hex(csv), true, ""),
                          no_commit, &error) &&
              error == "pack.ini missing required key: table.AutoCommit",
          "AutoCommit is mandatory (no legacy default)");

    PackInfo bad_commit;
    check(!parse_pack_ini(ini_text(roxingma::sha256_hex(csv), true, "3"),
                          bad_commit, &error) &&
              error == "pack.ini AutoCommit",
          "AutoCommit outside 0/1/2 rejected");

    // Every key marked required in DATA-PACK-SPEC §3.2 must be present.
    // Remove each one in turn and verify the exact qualified key is reported.
    const std::string full_ini = ini_text(roxingma::sha256_hex(csv));
    static const char* const kRequiredLines[] = {
        "FormatVersion = 1", "PackId = demo-pack", "PackVersion = 1.0.0",
        "DisplayName = Demo", "License = MIT", "LicenseFile = LICENSE",
        "SourceUrl = https://example.invalid/", "Redistributable = yes",
        "Warranty = none", "SourceFormat = csv", "DataFile = table.csv",
        "MaxCodeLen = 4", "Alphabet = abcdefghijklmnopqrstuvwxy",
        "AutoCommit = 1", "ConsentRequired = yes",
    };
    for (const char* line : kRequiredLines) {
        // Delete the entire line (from its start through the newline) so a
        // key that is a prefix of another value cannot mask the removal.
        std::string reduced;
        bool removed = false;
        std::size_t cursor = 0;
        while (cursor < full_ini.size()) {
            const std::size_t end = full_ini.find('\n', cursor);
            const std::size_t stop = end == std::string::npos
                                         ? full_ini.size() : end + 1;
            const std::string row = full_ini.substr(cursor, stop - cursor);
            if (!removed && row == std::string(line) + "\n") {
                removed = true;
            } else {
                reduced += row;
            }
            cursor = stop;
        }
        check(removed, "required line present");
        if (!removed) continue;
        PackInfo rejected;
        check(!parse_pack_ini(reduced, rejected, &error) &&
                  error.find("pack.ini missing required key: ") == 0,
              "missing required key rejected");
    }

    // Import source policy: zip only; bare CSV/TSV and unreadable paths
    // (directories or missing files) are rejected before any parsing.
    using roxingma::pack::import_policy_reject;
    check(import_policy_reject(true, std::string("PK\x03\x04rest")).empty(),
          "zip magic accepted");
    check(import_policy_reject(true, std::string("PK\x05\x06rest")).empty(),
          "empty zip magic accepted");
    check(!import_policy_reject(true, "code,text\na,A\n").empty(),
          "bare CSV rejected");
    check(!import_policy_reject(true, "a\tA\n").empty(), "bare TSV rejected");
    check(!import_policy_reject(false, std::string("PK\x03\x04rest")).empty(),
          "directory or missing path rejected");

    FileMap tampered = files;
    tampered[1].second += "zz,丁,70,single\n";
    check(!verify_files(tampered, info).ok, "CSV tampering rejected");

    PackInfo wrong_hash;
    (void)parse_pack_ini(ini_text(std::string(64, '0')), wrong_hash, &error);
    check(!verify_files(files, wrong_hash).ok, "DataSha256 mismatch rejected");

    FileMap missing = files;
    missing.erase(missing.begin() + 3);
    check(!verify_files(missing, info).ok, "missing NOTICE rejected");

    if (failures == 0) std::printf("data_pack_test: OK\n");
    return failures == 0 ? 0 : 1;
}
