// RosXingMa - shape-code IME for ReactOS
// SPDX-License-Identifier: MIT
//
// Windows-free validation of a RosXingMa data pack directory. The GUI and
// `rosxingma-table pack install` share this code so the consent and hash
// checks cannot drift apart.

#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace roxingma {
namespace pack {

struct PackInfo {
    std::string pack_id;
    std::string pack_version;
    std::string display_name;
    std::string license;
    std::string license_file;
    std::string source_url;
    std::string source_commit;
    std::string upstream_notice;
    bool redistributable = false;
    bool consent_required = false;
    std::string data_file;
    std::string data_sha256;
    std::uint32_t entry_count_expect = 0;
    std::uint8_t max_code_len = 0;
    std::uint8_t auto_commit = 0;  // 0 = explicit pick, 1 = full-length unique, 2 = any unique
    std::string alphabet;
};

bool parse_pack_ini(std::string_view text, PackInfo& out, std::string* error);

// basename -> file bytes. Only the five pack filenames are accepted.
using FileMap = std::vector<std::pair<std::string, std::string>>;

struct VerifyResult {
    bool ok = false;
    std::string error;
    std::size_t entry_count = 0;
};

VerifyResult verify_files(const FileMap& files, const PackInfo& info);

// Import source policy (0.0.16): only a complete zip data pack may be
// imported. Bare CSV/TSV/TXT and extracted directories are rejected before
// any parsing. Returns a user-facing reason, or empty when acceptable.
std::string import_policy_reject(bool readable, const std::string& bytes);

}  // namespace pack
}  // namespace roxingma
