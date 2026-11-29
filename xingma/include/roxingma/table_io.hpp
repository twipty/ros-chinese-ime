// RosXingMa - shape-code IME for ReactOS
// SPDX-License-Identifier: MIT
//
// libtableio: text code table -> normalized intermediate records -> dat v2.
// Parsing rules follow xingma/docs/TABLE-IMPORT-SPEC.md (v1.1). Only the
// formats in P2 scope are supported here: canonical CSV and TSV. fcitx 5,
// ibus-table and Rime detection belong to P5.

#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace roxingma {
namespace tableio {

enum class Format { Csv, Tsv, Unsupported };

struct RawEntry {
    std::string code;        // lowercase, alphabet letters only
    std::u32string text;     // one or more code points, no control chars
    std::uint32_t rank;      // 1 = best; larger = worse
    std::uint8_t type;       // 0 = single, 1 = word
    std::uint8_t flags;      // bit0 = composition-only
    std::uint32_t src_line;
};

struct Reject {
    std::uint32_t line;
    std::string reason;
};

struct ParseOptions {
    std::string name = "ImportedShape";
    std::uint8_t max_code_len = 0;   // 0 = infer from data
    std::uint8_t auto_commit = 0;
    std::size_t max_line_bytes = 64 * 1024;
    std::size_t max_lines = 2000000;
};

struct ParseResult {
    std::vector<RawEntry> entries;
    std::vector<Reject> rejects;
    std::string alphabet;            // inferred, sorted lowercase letters
    std::uint8_t max_code_len = 0;   // inferred unless overridden
    std::size_t total_lines = 0;
    bool ok = false;
    std::string error;

    // Human-readable summary for CLI / import reports.
    std::string report() const;
};

// Format sniffing per TABLE-IMPORT-SPEC §7 (P2 subset): binary signatures and
// unsupported text formats are reported as Unsupported with a hint in `hint`.
Format detect_format(const std::string& content, const std::string& extension,
                     std::string& hint);

// Parse CSV/TSV content into raw records. Never silently drops a line: bad
// lines are recorded in `rejects`. No partial result is marked ok.
ParseResult parse(const std::string& content, Format format,
                  const ParseOptions& options);

// Sort by (code, rank, text) and keep the smallest rank per (code, text).
std::vector<RawEntry> normalize(std::vector<RawEntry> entries);

// UTF-32 <-> UTF-8 helpers (strict; no replacement characters).
bool decode_utf8(std::string_view bytes, std::u32string& out);
std::string encode_utf8(const std::u32string& text);

}  // namespace tableio
}  // namespace roxingma
