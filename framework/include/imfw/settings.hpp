// imfw — reusable IMM32 input-method framework for ReactOS
// SPDX-License-Identifier: MIT
// See LICENSE and NOTICE.txt at the repository root.
//
// M6: the ONE aggregate settings value object shared by the settings dialog,
// the persistence seam and the engine/session policy. Platform-free and
// data-free (no Windows headers, no pinyin knowledge) so it builds and is
// unit-tested on the Linux host exactly like the rest of the framework core.
//
// Why one struct: the old switches lived in four places (scheme sentence flag,
// session full_glyph, session punct_fullwidth, hardcoded pager size). A single
// value object gives the dialog one thing to edit, the store one blob to write,
// and reload_sessions one snapshot to hand to every rebuilt session. Missing
// or corrupt fields fall back individually to the default that preserves
// today's behaviour — a settings file can never make the IME crash (S0 AC2).

#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

namespace imfw {

// Which pair of keys pages the candidate list. The default keeps BOTH pairs
// working (`-`/`=` and `,`/`.`) exactly as before M6.
enum class PageKeys : std::uint8_t {
    DashEqualCommaPeriod = 0,  // '-' '=' ',' '.' (legacy, default)
    CommaPeriod = 1,           // ',' '.' only
    DashEqual = 2,             // '-' '=' only
};

// Candidate window rows: horizontal is a single row (legacy); vertical puts
// one candidate per row. Purely a rendering hint kept in Settings so the
// dialog has a real persisted field without faking a feature.
enum class CandidateLayout : std::uint8_t {
    Horizontal = 0,
    Vertical = 1,
};

struct Settings {
    std::size_t candidate_count = 9;                 // 3 / 5 / 9
    PageKeys page_keys = PageKeys::DashEqualCommaPeriod;
    bool sentence_enabled = true;                    // M5 whole-sentence ON
    // U1/M6-F2: component-pinyin U-mode, on by default; off means feed()
    // behaves byte-for-byte as before M6-F2.
    bool u_mode_enabled = true;
    // S2 R3: two INDEPENDENT switches. `fullwidth` widens printable ASCII
    // letters/digits/symbols on commit (character width); it does not touch
    // punctuation. `force_english_punctuation` selects English vs Chinese
    // PUNCTUATION glyphs; it does not touch character width. Changing either
    // one never moves the other.
    bool fullwidth = false;                          // ASCII character width: half on (brand default)
    bool force_english_punctuation = false;          // English punctuation glyphs
    CandidateLayout candidate_layout = CandidateLayout::Horizontal;
    std::uint32_t ui_font_size = 12;                 // candidate/UI font size in points
    // Font family is stored (3 zones) but has no renderer wiring this round;
    // the dialog shows it as a persisted, editable field — not a fake toggle.
    std::string font_candidate;
    std::string font_composition;
    std::string font_toolbar;
    std::uint32_t candidate_color = 0x00000000;      // 0x00RRGGBB, 0 = theme default

    // Text wire format: "key=value\n", ASCII keys, one field per line. Unknown
    // keys are ignored and invalid values fall back field-by-field, so a
    // future field can be added without invalidating older blobs.
    std::string serialize() const;
    static Settings deserialize(const std::string& blob);
};

}  // namespace imfw
