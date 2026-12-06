// imfw — reusable IMM32 input-method framework for ReactOS
// SPDX-License-Identifier: MIT
// See LICENSE and NOTICE.txt at the repository root.
//
// LAYER (2026-12-02): moved out of framework/include/imfw under the same
// discipline as A0-3 (key_char_win32.hpp). The seven-icon mapping is a Win32
// toolbar presentation contract -- a second frontend or another Scheme does
// not have to implement it -- so it belongs with the window that paints it.
// `namespace imfw` is kept and the host test includes this header through an
// explicit path; no GDI type leaks into core.
//
// M6/P9 S2 rework: the floating toolbar no longer prints a text caption. Seven
// icon buttons ARE the status indicator: their fill/colour carries the state
// that used to be spelled out as [快]/[全], 开/关, 全角/半角 etc. Keeping the
// state->icon mapping here (platform-free) means the Win32 painter and the
// host tests pin the same booleans; no GDI header leaks into the core.
//
// R11 (2026-12-01): Punctuation is a SEPARATE button. `fullwidth` widens ASCII
// letters/digits/symbols, `english_punctuation` selects Chinese vs English
// punctuation glyphs; one can never move the other.
//
// 2026-12-01 UI-ICON-SPEC.md adjustment: halfwidth is the default (the
// crescent is the themed icon), and the accent colour is injected by the
// assembled Scheme instead of hard-coded in the Win32 painter.

#pragma once

#include <cstdint>

namespace imfw {

enum class ToolbarIcon : int {
    Open = 0,          // 中/英：product badge SVG = open, ink "A" = English
    Width = 1,         // 半角/全角：crescent vs full moon (ASCII width only)
    Punctuation = 2,   // 中文「。，」vs 英文「,.」：punctuation language only
    Glyph = 3,         // [快]/[全]：预栅格位图（16x16 墨迹，photocraft 文字重生成）
    Sentence = 4,      // 整句输入：on/off, last line same length in both states
    Settings = 5,      // ⚙ 预栅格位图：click opens the dialog
    Keyboard = 6,      // ⌨ 预栅格位图：pressed = inverted colours
};

inline constexpr int kToolbarIconCount = 7;

struct ToolbarState {
    bool open = true;
    bool fullwidth = false;  // 2026-12-01: halfwidth is the default
    bool english_punctuation = false;  // false = Chinese punctuation (active)
    bool full_glyph = false;
    bool sentence_enabled = true;
    // Capability, not state: false removes the Sentence button from the strip
    // instead of showing a switch that cannot do anything (shape IMEs have no
    // whole-sentence decoder). pipa keeps the default true.
    bool sentence_available = true;
    bool keyboard_visible = false;
    std::uint32_t accent_rgb = 0;  // 0x00RRGGBB; injected by the assembled Scheme, 0 = neutral

    // Settings is a pure action, so it is never "active"; the other six map
    // directly to the state shown by their icon. Punctuation is active in the
    // Chinese state, matching the brand sheet's rose 「。」 over grey 「,.」.
    constexpr bool icon_active(int index) const noexcept {
        switch (index) {
        case static_cast<int>(ToolbarIcon::Open):        return open;
        case static_cast<int>(ToolbarIcon::Width):       return fullwidth;
        case static_cast<int>(ToolbarIcon::Punctuation): return !english_punctuation;
        case static_cast<int>(ToolbarIcon::Glyph):       return full_glyph;
        case static_cast<int>(ToolbarIcon::Sentence):    return sentence_enabled;
        case static_cast<int>(ToolbarIcon::Keyboard):    return keyboard_visible;
        case static_cast<int>(ToolbarIcon::Settings):
        default:                                         return false;
        }
    }
};

}  // namespace imfw
