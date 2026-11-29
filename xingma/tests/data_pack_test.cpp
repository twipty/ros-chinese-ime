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

    PackInfo legacy;
    check(parse_pack_ini(ini_text(roxingma::sha256_hex(csv), true, ""),
                         legacy, &error) && legacy.auto_commit == 0,
          "legacy pack without AutoCommit defaults to explicit pick");

    PackInfo bad_commit;
    check(!parse_pack_ini(ini_text(roxingma::sha256_hex(csv), true, "3"),
                          bad_commit, &error) &&
              error == "pack.ini AutoCommit",
          "AutoCommit outside 0/1/2 rejected");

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
