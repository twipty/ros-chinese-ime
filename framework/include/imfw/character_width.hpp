// imfw — reusable IMM32 input-method framework for ReactOS
// SPDX-License-Identifier: MIT
// See LICENSE and NOTICE.txt at the repository root.
//
// M6 S2 R3 (owner 2026-12-01): the full/halfwidth switch is a CHARACTER WIDTH
// control, not a punctuation control. When on, printable ASCII letters, digits
// and symbols are emitted as their fullwidth forms (U+FF01..U+FF5E); space is
// U+3000. It is deliberately SEPARATE from Chinese-vs-English punctuation:
// changing width never changes which punctuation glyph a scheme returns, and
// changing punctuation never changes letter width.
//
// Windows-free and data-free so the same function is pinned by a host test and
// reused by any second frontend. Chinese candidates and already-fullwidth
// punctuation are outside the ASCII range and pass through untouched.

#pragma once

#include <string>

namespace imfw {

// Convert printable ASCII (0x21..0x7E plus space) to the Unicode fullwidth
// block; leave control characters and every non-ASCII code point as-is.
// Halfwidth mode is the identity function.
// ASCII punctuation (0x21..0x2F, 0x3A..0x40, 0x5B..0x60, 0x7B..0x7E).
// When the independent Chinese-punctuation switch is on, these keys belong
// to that switch, not to the width switch. Letters/digits are never affected.
inline bool is_ascii_punctuation(char32_t cp) noexcept {
    return (cp >= 0x21 && cp <= 0x2F) || (cp >= 0x3A && cp <= 0x40) ||
           (cp >= 0x5B && cp <= 0x60) || (cp >= 0x7B && cp <= 0x7E);
}

inline std::u32string apply_character_width(const std::u32string& text,
                                            bool fullwidth) {
    if (!fullwidth) return text;
    std::u32string out;
    out.reserve(text.size());
    for (const char32_t cp : text) {
        if (cp == U' ') {
            out.push_back(U'\u3000');
        } else if (cp >= 0x21 && cp <= 0x7E) {
            out.push_back(cp + 0xFEE0);  // '!' -> U+FF01, '~' -> U+FF5E
        } else {
            out.push_back(cp);  // CJK, fullwidth punctuation, controls, ...
        }
    }
    return out;
}

}  // namespace imfw
