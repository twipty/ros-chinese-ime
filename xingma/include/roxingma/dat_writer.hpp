// RosXingMa - shape-code IME for ReactOS
// SPDX-License-Identifier: MIT
//
// Deterministic writer for shape.dat v2. Pure function: identical entries and
// options always produce byte-identical output (no timestamps, no hash seed).

#pragma once

#include <roxingma/table_io.hpp>

#include <string>

namespace roxingma {
namespace tableio {

struct DatOptions {
    std::string name = "ImportedShape";
    std::string alphabet;            // required; lowercase a-z, >= 2 letters
    std::uint8_t max_code_len = 4;   // 1..8
    std::uint8_t auto_commit = 0;    // 0/1/2
    std::string source;              // optional fingerprint, empty = none
};

struct DatResult {
    bool ok = false;
    std::string bytes;
    std::string error;
};

DatResult build_dat(const std::vector<RawEntry>& entries,
                    const DatOptions& options);

}  // namespace tableio
}  // namespace roxingma
