// imfw — reusable IMM32 input-method framework for ReactOS
// SPDX-License-Identifier: MIT
// See LICENSE and NOTICE.txt at the repository root.
//
// Win32 virtual-key -> physical soft key, as a Windows-header-free pure table.
// soft_keyboard.cpp includes <windows.h> and cannot be host-tested; keeping
// both the full VK mapping and the physical-key scan sequence here (same A0-3
// pattern as key_char_win32.hpp) lets the host pin every VK with no GDI, no
// IMM32 and no <windows.h>. The numeric values are Win32's VK codes, but this
// is a data table, not a platform call.
//
// soft_key_physical_from_ascii_upper() (the 26 letters after DEF-008) already
// lives in soft_keyboard_data.hpp. This header owns the *remaining* VK codes
// (digits, OEM punctuation, function keys) plus one authoritative scan list.
//
// DEF-010: the scan list used to start with ASCII 0x60 (`L'`'`). Win32's
// backquote key is VK_OEM_3 (0xC0); 0x60 is not a VK, so physical_from_vk()
// returned None and the backquote key never highlighted or emitted. Keeping
// the scan list and the mapping in this one header makes the two structurally
// testable against each other instead of trusting two parallel Win32-TU lists.

#pragma once

#include <cstdint>

#include "soft_keyboard_data.hpp"

namespace imfw {

// Win32 VK numeric values (no windows.h dependency). Every one is pinned to
// the real <windows.h> macro with a static_assert in soft_keyboard.cpp.
namespace soft_key_vk {
inline constexpr int Back = 0x08;
inline constexpr int Tab = 0x09;
inline constexpr int Return = 0x0D;
inline constexpr int Shift = 0x10;
inline constexpr int Capital = 0x14;
inline constexpr int Escape = 0x1B;
inline constexpr int Space = 0x20;
inline constexpr int Insert = 0x2D;
inline constexpr int Delete = 0x2E;
inline constexpr int LShift = 0xA0;
inline constexpr int RShift = 0xA1;
inline constexpr int Oem1 = 0xBA;      // ; :
inline constexpr int OemPlus = 0xBB;   // = +
inline constexpr int OemComma = 0xBC;  // , <
inline constexpr int OemMinus = 0xBD;  // - _
inline constexpr int OemPeriod = 0xBE; // . >
inline constexpr int Oem2 = 0xBF;      // / ?
inline constexpr int Oem3 = 0xC0;      // ` ~  (NOT ASCII 0x60)
inline constexpr int Oem4 = 0xDB;      // [ {
inline constexpr int Oem5 = 0xDC;      // \ |
inline constexpr int Oem6 = 0xDD;      // ] }
inline constexpr int Oem7 = 0xDE;      // ' "
}  // namespace soft_key_vk

// Full Win32 VK -> physical key mapping. The A..Z range delegates to the
// already-pinned OS-free letter switch in soft_keyboard_data.hpp (DEF-008).
// Digits use an explicit 0..9 array because SoftKeyPhysicalKey enumerates
// Digit1..Digit9, Digit0 — not numeric order.
inline SoftKeyPhysicalKey soft_key_physical_from_vk(int vk) noexcept {
    namespace V = soft_key_vk;
    if (vk == V::Back) return SoftKeyPhysicalKey::Backspace;
    if (vk == V::Oem3) return SoftKeyPhysicalKey::Backquote;
    if (vk >= static_cast<int>(L'0') && vk <= static_cast<int>(L'9')) {
        static constexpr SoftKeyPhysicalKey kDigits[10] = {
            SoftKeyPhysicalKey::Digit0, SoftKeyPhysicalKey::Digit1,
            SoftKeyPhysicalKey::Digit2, SoftKeyPhysicalKey::Digit3,
            SoftKeyPhysicalKey::Digit4, SoftKeyPhysicalKey::Digit5,
            SoftKeyPhysicalKey::Digit6, SoftKeyPhysicalKey::Digit7,
            SoftKeyPhysicalKey::Digit8, SoftKeyPhysicalKey::Digit9,
        };
        return kDigits[vk - static_cast<int>(L'0')];
    }
    if (vk == V::OemMinus) return SoftKeyPhysicalKey::Minus;
    if (vk == V::OemPlus) return SoftKeyPhysicalKey::Equal;
    if (vk == V::Tab) return SoftKeyPhysicalKey::Tab;
    if (vk >= static_cast<int>(L'A') && vk <= static_cast<int>(L'Z'))
        return soft_key_physical_from_ascii_upper(vk);
    if (vk == V::Oem4) return SoftKeyPhysicalKey::BracketLeft;
    if (vk == V::Oem6) return SoftKeyPhysicalKey::BracketRight;
    if (vk == V::Oem5) return SoftKeyPhysicalKey::Backslash;
    if (vk == V::Capital) return SoftKeyPhysicalKey::CapsLock;
    if (vk == V::Oem1) return SoftKeyPhysicalKey::Semicolon;
    if (vk == V::Oem7) return SoftKeyPhysicalKey::Quote;
    if (vk == V::Return) return SoftKeyPhysicalKey::Enter;
    if (vk == V::LShift || vk == V::Shift) return SoftKeyPhysicalKey::Shift;
    if (vk == V::RShift) return SoftKeyPhysicalKey::RightShift;
    if (vk == V::OemComma) return SoftKeyPhysicalKey::Comma;
    if (vk == V::OemPeriod) return SoftKeyPhysicalKey::Period;
    if (vk == V::Oem2) return SoftKeyPhysicalKey::Slash;
    if (vk == V::Insert) return SoftKeyPhysicalKey::Insert;
    if (vk == V::Delete) return SoftKeyPhysicalKey::Delete;
    if (vk == V::Space) return SoftKeyPhysicalKey::Space;
    if (vk == V::Escape) return SoftKeyPhysicalKey::Escape;
    return SoftKeyPhysicalKey::None;
}

// Authoritative physical-key scan sequence: first held key wins, modifiers
// are checked after the letter/digit they may modify. Every entry MUST be a
// VK that soft_key_physical_from_vk() maps to a live slot (pinned by tests).
// This is the exact sequence the Win32 UI uses for highlight + R14 output.
inline constexpr int kSoftKeyPhysicalScanVks[] = {
    soft_key_vk::Oem3,  // DEF-010: backquote, was ASCII 0x60 (never mapped)
    static_cast<int>(L'1'), static_cast<int>(L'2'), static_cast<int>(L'3'),
    static_cast<int>(L'4'), static_cast<int>(L'5'), static_cast<int>(L'6'),
    static_cast<int>(L'7'), static_cast<int>(L'8'), static_cast<int>(L'9'),
    static_cast<int>(L'0'), soft_key_vk::OemMinus, soft_key_vk::OemPlus,
    static_cast<int>(L'Q'), static_cast<int>(L'W'), static_cast<int>(L'E'),
    static_cast<int>(L'R'), static_cast<int>(L'T'), static_cast<int>(L'Y'),
    static_cast<int>(L'U'), static_cast<int>(L'I'), static_cast<int>(L'O'),
    static_cast<int>(L'P'), soft_key_vk::Oem4, soft_key_vk::Oem6,
    soft_key_vk::Oem5,
    static_cast<int>(L'A'), static_cast<int>(L'S'), static_cast<int>(L'D'),
    static_cast<int>(L'F'), static_cast<int>(L'G'), static_cast<int>(L'H'),
    static_cast<int>(L'J'), static_cast<int>(L'K'), static_cast<int>(L'L'),
    soft_key_vk::Oem1, soft_key_vk::Oem7,
    static_cast<int>(L'Z'), static_cast<int>(L'X'), static_cast<int>(L'C'),
    static_cast<int>(L'V'), static_cast<int>(L'B'), static_cast<int>(L'N'),
    static_cast<int>(L'M'),
    soft_key_vk::OemComma, soft_key_vk::OemPeriod, soft_key_vk::Oem2,
    soft_key_vk::Space, soft_key_vk::Back, soft_key_vk::Tab,
    soft_key_vk::Return, soft_key_vk::Capital, soft_key_vk::LShift,
    soft_key_vk::RShift, soft_key_vk::Insert, soft_key_vk::Delete,
    soft_key_vk::Escape,
};
inline constexpr std::size_t kSoftKeyPhysicalScanCount =
    sizeof(kSoftKeyPhysicalScanVks) / sizeof(kSoftKeyPhysicalScanVks[0]);

// DEF-012 (S1 Q2=A): the slot a PHYSICAL KEY PRESS owns on the drawn keyboard,
// as handed down by the IME key path. It resolves exactly like the polling scan
// above -- same VK table, same slot table -- with one deliberate difference:
// a modifier owns nothing. Shift/Caps already drive current_case() (the key
// faces flip to their upper layer); they are not "which symbol key is held",
// and lighting them would show a state no other part of the UI agrees with.
//
// Returning -1 for BOTH "unmapped" and "modifier" is what lets SoftKeyPress::
// note_key() ignore an unrelated key release with one rule instead of two --
// otherwise releasing Ctrl while `q` is held would darken `q`.
inline int soft_key_mirror_slot_for_vk(int vk) noexcept {
    namespace V = soft_key_vk;
    if (vk == V::Shift || vk == V::LShift || vk == V::RShift ||
        vk == V::Capital)
        return -1;
    return soft_key_slot_for_physical(soft_key_physical_from_vk(vk));
}

}  // namespace imfw
