// imfw — reusable input-method framework for RosPinyin
// SPDX-License-Identifier: MIT
//
// A1-2: Haiku -> imfw translation (see key_translate_haiku.h).
//
// Unlike Win32 (which must map a VK number through key_char_win32.hpp), Haiku
// input_server delivers the character in the message itself:
//   * "bytes"  : const char* UTF-8 sequence for the key, e.g. "a", "中", "\x7f"
//   * "raw_char": int32 raw key code (used here only for Backspace/Esc fallback)
//   * "modifiers": int32 bitmask (B_CONTROL_KEY / B_OPTION_KEY / B_SHIFT_KEY)
//   * what     : B_KEY_DOWN or B_KEY_UP
// Decoding `bytes` to the first UTF-8 code point gives event.ch directly, so no
// VK/OEM constant ever appears here -- check_core.py enforces that.

#include "key_translate_haiku.h"

#include <Message.h>
#include <OS.h>
#include <InterfaceDefs.h>   // B_SHIFT_KEY / B_CONTROL_KEY / B_OPTION_KEY, B_BACKSPACE...
#include <TypeConstants.h>  // B_STRING_TYPE

#include <cstdint>

namespace imfw {
namespace haiku {
namespace {

// Decode the first UTF-8 code point of a NUL-terminated string. Returns 0 for
// empty/invalid input. This mirrors the core's UTF-8 reader without including
// it (A1 must not link imfw-engine); A2 may replace this with the core helper.
char32_t first_code_point(const char* bytes) {
    if (bytes == nullptr || *bytes == '\0') return 0;
    const auto lead = static_cast<unsigned char>(bytes[0]);
    if (lead < 0x80) return static_cast<char32_t>(lead);
    if ((lead & 0xE0) == 0xC0) {
        const auto b1 = static_cast<unsigned char>(bytes[1]);
        if ((b1 & 0xC0) != 0x80) return 0;
        return static_cast<char32_t>(((lead & 0x1F) << 6) | (b1 & 0x3F));
    }
    if ((lead & 0xF0) == 0xE0) {
        const auto b1 = static_cast<unsigned char>(bytes[1]);
        const auto b2 = static_cast<unsigned char>(bytes[2]);
        if ((b1 & 0xC0) != 0x80 || (b2 & 0xC0) != 0x80) return 0;
        return static_cast<char32_t>(((lead & 0x0F) << 12) |
                                     ((b1 & 0x3F) << 6) | (b2 & 0x3F));
    }
    if ((lead & 0xF8) == 0xF0) {
        const auto b1 = static_cast<unsigned char>(bytes[1]);
        const auto b2 = static_cast<unsigned char>(bytes[2]);
        const auto b3 = static_cast<unsigned char>(bytes[3]);
        if ((b1 & 0xC0) != 0x80 || (b2 & 0xC0) != 0x80 ||
            (b3 & 0xC0) != 0x80) return 0;
        return static_cast<char32_t>(((lead & 0x07) << 18) |
                                     ((b1 & 0x3F) << 12) |
                                     ((b2 & 0x3F) << 6) | (b3 & 0x3F));
    }
    return 0;
}

// Control keys arrive as a single control byte in `bytes`; map the ones the
// framework owns. Haiku uses B_ESCAPE / B_BACKSPACE codes in raw_char for the
// non-printing keys, so check both the decoded char and raw_char.
KeyKind kind_for(char32_t ch, int32 rawChar, bool ctrl, bool alt, bool shift) {
    if (ch == 0x7f || rawChar == 0x7f || rawChar == B_BACKSPACE)
        return KeyKind::Backspace;
    if (ch == 0x1b || rawChar == B_ESCAPE) return KeyKind::Escape;
    if (ch == '\n' || ch == '\r' || rawChar == B_RETURN) return KeyKind::Enter;
    if (rawChar == B_SHIFT_KEY || rawChar == B_LEFT_SHIFT_KEY ||
        rawChar == B_RIGHT_SHIFT_KEY) return KeyKind::Shift;
    // Framework-owned toggles (Ctrl+Alt+G/S/Space), same as Win32 A1.
    // DEF-034 (2027-01-01, P4): moved off Ctrl+Shift for cross-platform
    // consistency -- Win32 lost those combos to system layout switching.
    if (ctrl && alt && ch == U'G') return KeyKind::ModeToggle;
    if (ctrl && alt && ch == U'S') return KeyKind::SentenceToggle;
    if (ctrl && alt && rawChar == B_SPACE) return KeyKind::LanguageToggle;
    return KeyKind::Other;
}

}  // namespace

KeyEvent key_event_from(const BMessage* message) {
    KeyEvent event;
    if (message == nullptr) return event;

    event.key_up = (message->what == B_KEY_UP);

    int32 modifiers = 0;
    if (message->FindInt32("modifiers", &modifiers) != B_OK) modifiers = 0;
    const bool ctrl = (modifiers & B_CONTROL_KEY) != 0;
    const bool alt = (modifiers & B_OPTION_KEY) != 0;
    const bool shift = (modifiers & B_SHIFT_KEY) != 0;
    event.ctrl = ctrl;
    event.alt = alt;

    const char* bytes = nullptr;
    ssize_t len = 0;
    if (message->FindData("bytes", B_STRING_TYPE,
                          reinterpret_cast<const void**>(&bytes), &len) == B_OK) {
        event.ch = first_code_point(bytes);
    }

    int32 rawChar = 0;
    if (message->FindInt32("raw_char", &rawChar) != B_OK) rawChar = 0;
    event.kind = kind_for(event.ch, rawChar, ctrl, alt, shift);

    // Haiku has no VK number; the raw_char is the closest platform key code
    // and is stored in vk so the (future) scheme sees a stable identifier.
    event.vk = static_cast<std::uint32_t>(rawChar);
    return event;
}

}  // namespace haiku
}  // namespace imfw
