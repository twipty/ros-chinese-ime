// RosPinyin - Simplified Chinese pinyin IME for ReactOS
// SPDX-License-Identifier: MIT
// See LICENSE and NOTICE.txt at the repository root.
//
// M6 Settings wire format. Deliberately a hand-rolled key=value text format:
// readable, diffable, repairable with `type`, and tolerant of partial damage —
// each field validates on its own so one bad line cannot discard the rest.
// This mirrors the `.cfg` tradition of the M5 sentence switch.

#include <imfw/settings.hpp>

#include <cstdlib>
#include <string>

namespace imfw {
namespace {

// Parse a bounded unsigned decimal; reject negative, non-digits and overflow.
bool parse_uint(const std::string& text, std::uint32_t& out) {
    if (text.empty()) return false;
    unsigned long long value = 0;
    for (const char c : text) {
        if (c < '0' || c > '9') return false;
        value = value * 10 + static_cast<unsigned>(c - '0');
        if (value > 0xFFFFFFFFULL) return false;
    }
    out = static_cast<std::uint32_t>(value);
    return true;
}

std::string key_value(const char* key, const std::string& value) {
    return std::string(key) + "=" + value + "\n";
}

}  // namespace

std::string Settings::serialize() const {
    std::string blob;
    blob += key_value("version", "1");
    blob += key_value("candidate_count", std::to_string(candidate_count));
    blob += key_value("page_keys", std::to_string(static_cast<int>(page_keys)));
    blob += key_value("sentence_enabled", sentence_enabled ? "1" : "0");
    blob += key_value("u_mode_enabled", u_mode_enabled ? "1" : "0");
    blob += key_value("fullwidth", fullwidth ? "1" : "0");
    blob += key_value("force_english_punctuation",
                      force_english_punctuation ? "1" : "0");
    blob += key_value("candidate_layout",
                      std::to_string(static_cast<int>(candidate_layout)));
    blob += key_value("ui_font_size", std::to_string(ui_font_size));
    blob += key_value("font_candidate", font_candidate);
    blob += key_value("font_composition", font_composition);
    blob += key_value("font_toolbar", font_toolbar);
    blob += key_value("candidate_color", std::to_string(candidate_color));
    return blob;
}

Settings Settings::deserialize(const std::string& blob) {
    Settings out;  // defaults; every field only changes on a valid line
    std::size_t pos = 0;
    while (pos < blob.size()) {
        std::size_t end = blob.find('\n', pos);
        if (end == std::string::npos) end = blob.size();
        std::string line = blob.substr(pos, end - pos);
        pos = end + 1;

        // Strip a trailing '\r' from CRLF files.
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const std::size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        const std::string key = line.substr(0, eq);
        const std::string value = line.substr(eq + 1);

        if (key == "candidate_count") {
            std::uint32_t n = 0;
            if (parse_uint(value, n) && (n == 3 || n == 5 || n == 9)) {
                out.candidate_count = static_cast<std::size_t>(n);
            }
        } else if (key == "page_keys") {
            std::uint32_t n = 0;
            if (parse_uint(value, n) && n <= 2) {
                out.page_keys = static_cast<PageKeys>(n);
            }
        } else if (key == "sentence_enabled") {
            if (value == "0" || value == "1") out.sentence_enabled = (value == "1");
        } else if (key == "u_mode_enabled") {
            if (value == "0" || value == "1") out.u_mode_enabled = (value == "1");
        } else if (key == "fullwidth") {
            if (value == "0" || value == "1") out.fullwidth = (value == "1");
        } else if (key == "force_english_punctuation") {
            if (value == "0" || value == "1") {
                out.force_english_punctuation = (value == "1");
            }
        } else if (key == "candidate_layout") {
            std::uint32_t n = 0;
            if (parse_uint(value, n) && n <= 1) {
                out.candidate_layout = static_cast<CandidateLayout>(n);
            }
        } else if (key == "ui_font_size") {
            std::uint32_t n = 0;
            if (parse_uint(value, n) && n >= 8 && n <= 72) out.ui_font_size = n;
        } else if (key == "font_candidate") {
            out.font_candidate = value;
        } else if (key == "font_composition") {
            out.font_composition = value;
        } else if (key == "font_toolbar") {
            out.font_toolbar = value;
        } else if (key == "candidate_color") {
            std::uint32_t n = 0;
            if (parse_uint(value, n) && n <= 0x00FFFFFF) out.candidate_color = n;
        }
        // "version" and unknown keys are intentionally ignored.
    }
    return out;
}

}  // namespace imfw
