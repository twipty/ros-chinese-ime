// imfw — reusable IMM32 input-method framework for ReactOS
// SPDX-License-Identifier: MIT
//
// Bridge between the IMM32 layer (host) and the UI windows (framework/platform/win32/ui).
// All window classes come from the Scheme, so every assembled IME renders
// its own set of windows.

#pragma once

#include "imm32_abi.h"

#include <imfw/candidate_pager.hpp>

#include <string>
#include <vector>

namespace imfw {

// Show or refresh the composition and candidate windows for hIMC.
// composition_text is the raw input string; segments is the engine's
// segmentation (used to underline boundaries); pager holds the current
// candidate page. Windows are created here, never in DllMain.
// full_glyph is ImeSessionState::full_glyph; when true the two popups split
// their text into WenJin plane fonts. The UI layer never queries state itself.
void UiShow(rpimm::InputContext hIMC, const wchar_t* composition_text,
           const std::vector<std::string>& segments,
           const CandidatePager& pager, bool full_glyph);

// Same as UiShow, but the caller already knows where the popups belong (a TSF
// frontend can ask ITfContextView::GetTextExt for the insertion point). The
// anchor is captured once per composition, exactly like the caret path; no
// per-keystroke re-anchoring is done here. Coordinates are screen coordinates.
void UiShowAt(rpimm::InputContext hIMC, const wchar_t* composition_text,
              const std::vector<std::string>& segments,
              const CandidatePager& pager, bool full_glyph,
              const POINT& anchor);

// Hide both windows without destroying them (composition committed/cancelled,
// input context deactivated). Safe to call repeatedly.
void UiHide(rpimm::InputContext hIMC);

// Destroy the per-HIMC windows and state (called when the IME is deselected).
void UiDestroy(rpimm::InputContext hIMC);

// Show the floating toolbar (bottom-right of the screen) with the scheme's
// label, the IME state ("拼:开" / "拼:关") and the session's glyph mode
// ("[快]" / "[全]"). `ime_open` is fOpen as the IMM32 layer reads it and
// `full_glyph` is ImeSessionState::full_glyph -- the UI layer never queries
// either itself.
void UiToolbarShow(rpimm::InputContext hIMC, bool ime_open, bool full_glyph);

// Repaint the toolbar if `ime_open` differs from what it currently shows.
// Cheap enough for a key path (one bool compare) and necessary there: fOpen
// changes without any window message reaching us -- our own Shift gesture, and
// imm32's Ctrl+Space which never enters this DLL.
void UiToolbarSetOpen(rpimm::InputContext hIMC, bool ime_open);

// Hide the toolbar (IME deselected / context deactivated).
void UiToolbarHide(rpimm::InputContext hIMC);

// Repaint after a [快]/[全] flip (Ctrl+Shift+G). The caller owns the mode
// state; this function only renders it and updates the remembered caption.
void UiToolbarRefresh(rpimm::InputContext hIMC, bool full_glyph);

// Frontend bridge for the floating toolbar. The UI layer normally reads the
// toolbar toggles through IMM32's acquire_session()/Win32Host(); a TSF TIP
// keeps its session in its own store, so it registers a bridge for its UI
// handle instead. When one is registered, update_toolbar_buttons() takes the
// five session toggles from state() and on_toolbar_action() offers every
// click to action() first; an action the bridge declines keeps the UI-layer
// default (Settings dialog, soft keyboard). `action` values are
// imfw::ui::ToolbarAction as int: 0 ToggleOpen, 1 ToggleWidth,
// 2 TogglePunctuation, 3 ToggleGlyph, 4 ToggleSentence, 5 OpenSettings,
// 6 ToggleKeyboard. `reload` runs after a successful Settings dialog so the
// frontend reloads its own sessions (the UI layer reloads IMM32's).
struct UiToolbarBridge {
    void* user;
    void (*state)(void* user, bool* open, bool* fullwidth,
                  bool* english_punctuation, bool* full_glyph,
                  bool* sentence_enabled);
    bool (*action)(void* user, int action);
    void (*reload)(void* user);
};
void UiToolbarSetBridge(rpimm::InputContext hIMC, const UiToolbarBridge& bridge);
void UiToolbarClearBridge(rpimm::InputContext hIMC);

// R14: while the soft keyboard is visible, a printable physical key maps to
// the symbol shown under that key on the selected page. Returns false for
// modifiers, Ctrl/Alt shortcuts, function keys and when the keyboard is hidden
// — the IMM32 layer then follows its normal key policy unchanged.
bool UiSoftKeySymbol(rpimm::InputContext hIMC, UINT vk, std::u32string* out);

// DEF-012: report one physical key to the soft keyboard's pressed-key mirror.
// The IME key path is the only place that sees every key while the focus sits
// in the target edit control, so the drawn keyboard learns "held" from here
// instead of from GetAsyncKeyState(). Same thread, plain function call — no
// message, no hook, nothing queued. Silent no-op when this HIMC has no UI
// context or the keyboard is closed.
void UiSoftKeyPress(rpimm::InputContext hIMC, UINT vk, bool down);

// Window-operation counters for the diagnostic trace. Kept here (instead of
// exposing framework/platform/win32/ui/ui_window.h) so the IMM32 layer never depends on UI
// headers. Absolute values, monotonically increasing over the process.
struct UiCounters {
    unsigned place_calls;    // geometry attempts
    unsigned place_changes;  // attempts that really moved/resized a window
    unsigned shows;          // ShowWindow calls that were not a no-op
    unsigned invalidates;    // InvalidateRect calls
};
UiCounters UiCountersSnapshot();

// Last geometry handed to the two popup windows, for the diagnostic trace.
// "The popup moved while I was paging" cannot be answered from key counters:
// it needs the rectangle the windows ended up with and the anchor it was
// computed from. anchor_from_caret records where the anchor came from:
//   0 = no caret at all; mouse position (GetCursorPos) was used
//   1 = GetCaretPos() + ClientToScreen of the focused window
//   2 = caller-provided anchor (UiShowAt; TSF ITfContextView::GetTextExt)
//   3 = IMR_QUERYCHARPOSITION answered by the focused window (DEF-030)
// anchor_from_caret is 0 only when no caret position could be obtained -- the
// one case where a stray mouse position can drag the popup somewhere else.
struct UiGeometry {
    int comp_x, comp_y, comp_w, comp_h;
    int cand_x, cand_y, cand_w, cand_h;
    int anchor_x, anchor_y;
    int anchor_from_caret;
};
UiGeometry UiLastGeometry();

}  // namespace imfw
