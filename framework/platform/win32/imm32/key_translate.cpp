// imfw — reusable IMM32 input-method framework for ReactOS
// SPDX-License-Identifier: MIT
//
// Win32 -> imfw translation (see key_translate.h). Split out of imm_entry.cpp
// in X2-d so that the file holding the 16 exports contains no key semantics at
// all -- only the jump from a native message to a framework call.

#include "key_translate.h"

#include "key_char_win32.hpp"
#include "result_string.h"
#include <imfw/emit_text.hpp>

#include <cstddef>

namespace imfw {
namespace win32 {
namespace {

constexpr BYTE kCtrlBit = 0x80;
constexpr BYTE kAltBit = 0x80;
constexpr BYTE kShiftBit = 0x80;
constexpr UINT kModeToggleVk = 'G';  // Ctrl+Alt+G -> [快]/[全]
constexpr UINT kSentenceToggleVk = 'S';  // Ctrl+Alt+S -> whole-sentence on/off
constexpr UINT kLanguageToggleVk = VK_SPACE;  // Ctrl+Alt+Space: reserved for fullwidth/halfwidth (no-op)

// lParam bit 31 of WM_KEYDOWN/WM_KEYUP: 1 = the key is being released. The
// same lParam is handed to ImeProcessKey, and it is the only transition
// information available anywhere in the IME path (ImeToAsciiEx gets none).
constexpr unsigned long kKeyUpBit = 0x80000000UL;

enum class KeyIndex { Shift = 0x10, Control = 0x11, Alt = 0x12 };

bool modifier_down(const BYTE* lpbKeyState, KeyIndex index, BYTE bit) {
    return lpbKeyState != nullptr &&
           (lpbKeyState[static_cast<int>(index)] & bit) != 0;
}

// The vk -> char table lives in key_char_win32.hpp (M3 shift fix, A0-3 moved
// it out of imfw-core). Besides
// being Windows-free and host-testable, the important change is the shift
// argument: the old signature could not express '?' (shift+/), '<' (shift+,)
// or '^' (shift+6), so those keys produced ch=0 / the unshifted character and
// never reached the Chinese punctuation router. The policy deciding which of
// these are selection / paging keys still lives in the Scheme (G4).

}  // namespace

KeyEvent key_event_from(UINT vk, unsigned long lParam,
                       const BYTE* lpbKeyState) {
    KeyEvent event;
    event.vk = vk;
    // Modifiers first: the character table needs `shift`. In the old order
    // event.ch was computed before shift was even read, which is exactly why
    // shifted punctuation could never be represented.
    const bool ctrl = modifier_down(lpbKeyState, KeyIndex::Control, kCtrlBit);
    const bool alt = modifier_down(lpbKeyState, KeyIndex::Alt, kAltBit);
    const bool shift = modifier_down(lpbKeyState, KeyIndex::Shift, kShiftBit);
    event.ch = key_char(vk, shift);
    // DEF-034: the framework-owned toggles moved off Ctrl+Shift (2027-01-01,
    // P4). The system claims every Ctrl+Shift+X combo for keyboard-layout
    // switching, so with a second layout installed the user was silently
    // switched away before this IME ever saw the key. Ctrl+Alt+G is the
    // framework-owned mode switch (FR-D5); bare Ctrl+G and Alt+G are ordinary
    // application keys and stay untouched.
    const bool mode_toggle =
        vk == kModeToggleVk && ctrl && alt && !shift;
    // Ctrl+Alt+Space is the reserved fullwidth/halfwidth hotkey. Requires
    // !shift so the three-modifier combo stays untouched; plain Space (a
    // selection key), Ctrl+Space (the primary Chinese/English hotkey,
    // CORE-19455 unreliable) and Alt+Space (the window menu) all differ by
    // another modifier, so no extra guard is needed.
    const bool language_toggle =
        vk == kLanguageToggleVk && ctrl && alt && !shift;
    const bool sentence_toggle =
        vk == kSentenceToggleVk && ctrl && alt && !shift;
    event.kind = mode_toggle ? KeyKind::ModeToggle
                 : sentence_toggle ? KeyKind::SentenceToggle
                 : language_toggle ? KeyKind::LanguageToggle
                 : vk == VK_BACK     ? KeyKind::Backspace
                 : vk == VK_ESCAPE   ? KeyKind::Escape
                 : vk == VK_SHIFT    ? KeyKind::Shift
                 : vk == VK_RETURN   ? KeyKind::Enter
                                     : KeyKind::Other;
    event.key_up = (lParam & kKeyUpBit) != 0;
    event.ctrl = ctrl;
    event.alt = alt;
    return event;
}

// DEF-030: commit through the standard IMM32 channel first. The UTF-16 result
// is stored in the input context (write_result_string) and only one
// WM_IME_COMPOSITION message with GCS_RESULTSTR is returned; the target
// application reads it via ImmGetCompositionStringW(GCS_RESULTSTR). Frameworks
// that ignore or swallow WM_IME_CHAR (Firefox, Chromium, GTK, SDL, AWT, Tk,
// Qt) all accept this path, and DefWindowProcW-based controls still receive
// their WM_CHAR once (it converts the composition result itself).
//
// Legacy fallback: if the input context cannot be written for any reason,
// emit one WM_IME_CHAR per UTF-16 code unit as before (surrogate pairs for
// non-BMP) -- the worst case is exactly the pre-DEF-030 behaviour.
//
// Audit 2026-11-17 §2.1 (P0): the buffer ImeToAsciiEx receives is a
// TRANSMSGLIST whose uMsgCount header is pre-filled by IMM32 with the buffer
// capacity. Messages must be written at list->TransMsg[0] (offset
// sizeof(UINT)), never at offset 0 -- that would clobber the header and shift
// every message by one slot, so IMM32 would read garbage and drop the last
// message. The capacity we honor is min(uMsgCount, kMaxEmit).
UINT emit_commit(rpimm::InputContext hIMC,
                 rpimm::TransMsgList* lpTransMsgList,
                 const std::u32string& text) {
    static_assert(sizeof(imfw::TransMsgSlot) == sizeof(rpimm::TransMsg),
                  "TRANSMESSAGE must stay layout-compatible with "
                  "imfw::TransMsgSlot");
    using rpimm_list = rpimm::TransMsgList;
#if defined(_WIN32) && !defined(_WIN64)
    // Win32 (ILP32) ABI: TRANSMESSAGE is 4-byte packed (UINT/WPARAM/LPARAM
    // all 4 bytes), so the array follows the header with no padding.
    static_assert(offsetof(rpimm_list, TransMsg) == sizeof(UINT),
                  "TRANSMSGLIST.TransMsg must follow uMsgCount directly "
                  "(no padding) on the 32-bit Win32 ABI");
#elif defined(_WIN64)
    // Win64 (LLP64) ABI: WPARAM/LPARAM are pointer-sized, so the struct is
    // pointer-aligned and the UINT header is followed by padding. The slot
    // still starts immediately after that alignment padding; asserting the
    // ILP32 offset here used to make every x64 build fail with (8 == 4).
    static_assert(offsetof(rpimm_list, TransMsg) == sizeof(void*),
                  "TRANSMSGLIST.TransMsg must start after header alignment "
                  "padding on the Win64 ABI");
#endif
    if (lpTransMsgList == nullptr || lpTransMsgList->uMsgCount == 0) return 0;
    const UINT capacity = lpTransMsgList->uMsgCount < imfw::kMaxEmitMessages
                              ? lpTransMsgList->uMsgCount
                              : imfw::kMaxEmitMessages;
    imfw::TransMsgSlot* const slots =
        reinterpret_cast<imfw::TransMsgSlot*>(lpTransMsgList->TransMsg);

    const std::u16string units = imfw::to_utf16_units(text);
    if (!units.empty() && write_result_string(hIMC, units)) {
        const std::uint32_t composed =
            imfw::emit_composition_commit(slots, capacity, text);
        if (composed != 0) return composed;
    }
    return imfw::emit_text(slots, capacity, text);
}

}  // namespace win32
}  // namespace imfw
