// imfw — reusable IMM32 input-method framework for ReactOS
// SPDX-License-Identifier: MIT
//
// See emit_text.hpp. Platform-independent (part of imfw-engine).

#include <imfw/emit_text.hpp>

namespace imfw {

std::u16string to_utf16_units(const std::u32string& text) {
    std::u16string out;
    out.reserve(text.size());
    for (const char32_t cp : text) {
        if (cp <= 0xFFFF) {
            out.push_back(static_cast<char16_t>(cp));
        } else {
            // Non-BMP: high + low surrogate, exactly as UTF-16 requires.
            const std::uint32_t v =
                static_cast<std::uint32_t>(cp) - 0x10000u;
            out.push_back(static_cast<char16_t>(0xD800u + (v >> 10)));
            out.push_back(static_cast<char16_t>(0xDC00u + (v & 0x3FFu)));
        }
    }
    return out;
}

std::uint32_t emit_composition_commit(TransMsgSlot* slots,
                                      std::uint32_t capacity,
                                      const std::u32string& text) {
    if (slots == nullptr || capacity == 0 || text.empty()) return 0;
    const std::u16string units = to_utf16_units(text);
    if (units.empty() || units.size() > kMaxResultUnits) return 0;
    slots[0].message = kImeCompositionMessage;
    slots[0].wparam = 0;
    slots[0].lparam = static_cast<std::intptr_t>(kGcsResultStr);
    return 1;
}

std::uint32_t emit_text(TransMsgSlot* slots, std::uint32_t capacity,
                        const std::u32string& text) {
    if (slots == nullptr || capacity == 0 || text.empty()) return 0;

    std::uint32_t written = 0;
    for (const char32_t cp : text) {
        // Reuse the pure conversion per code point, but commit a whole
        // character or nothing: writing one half of a surrogate pair when
        // capacity runs out would emit a dangling high/low surrogate.
        const std::u16string units = to_utf16_units(std::u32string(1, cp));
        if (written + units.size() > capacity) break;
        for (const char16_t unit : units) {
            slots[written].message = kImeCharMessage;
            slots[written].wparam = static_cast<std::uintptr_t>(unit);
            slots[written].lparam = 0;
            ++written;
        }
    }
    return written;
}

}  // namespace imfw
