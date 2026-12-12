// imfw — reusable IMM32 input-method framework for ReactOS
// SPDX-License-Identifier: MIT
// See LICENSE and NOTICE.txt at the repository root.
//
// A3-2 / P9 S0 Q5: the narrow UI backend interface, landed ahead of the Haiku
// frontend. It separates "what the IME shows" (platform-free state + toggles,
// shared by every frontend) from "how it is painted" (the Win32 WndProc/GDI
// backend, or a future Haiku BWindow). Core code depends only on this header —
// no <windows.h>, no GDI, no HWND — so check_core keeps the boundary honest.
//
// The window classes themselves stay platform-specific (toolbar.cpp etc.);
// this is NOT a rewrite of the GDI layer into a portable one. It is the thin
// seam a second frontend implements by wrapping its own windows.

// status: candidate — UI backend interface; soft keyboard U6 already widened it once

#pragma once

#include <string>

namespace imfw {

// The four independent session booleans the UI renders, with the platform-free
// toggle logic the toolbar buttons call. Kept here (not in a WndProc) so a
// click means the same thing on Win32 and Haiku (P9 readiness §7/§8).
struct UiState {
    bool open = true;             // Chinese (true) / English (false) - lone Shift
    bool fullwidth = false;       // halfwidth default - Ctrl+Shift+Space
    bool full_glyph = false;      // [快] (false) / [全] (true) - Ctrl+Shift+G
    bool sentence_enabled = true; // whole-sentence mode - Ctrl+Shift+S (display only)

    void toggle_open() noexcept { open = !open; }
    void toggle_width() noexcept { fullwidth = !fullwidth; }
    void toggle_glyph() noexcept { full_glyph = !full_glyph; }
    // Sentence mode is owned by M5/M6 settings; the toolbar only displays it,
    // so there is deliberately no toggle here.
};

// The rendering seam. A backend receives ready-made values; it never queries
// session state itself (the IMM32 layer owns that rule today too). Text is
// passed as UTF-32 so a Haiku backend converts to be:string and a Win32 backend
// converts to UTF-16 for GDI/emit_text — neither conversion leaks into core.
class UiBackend {
public:
    virtual ~UiBackend() = default;

    // Toolbar caption, e.g. L"拼:开·中·全角[快]". An empty label hides it.
    virtual void set_toolbar(const std::wstring& label) = 0;

    // Composition preview; empty text closes the popup.
    virtual void show_composition(const std::u32string& text) = 0;

    // Hide composition/candidate popups (commit or cancel).
    virtual void hide() = 0;

    // Commit a soft-key symbol or picked text through the platform's emit path
    // (WM_IME_CHAR TRANSMESSAGE on IMM32, be:string insert on Haiku).
    virtual void emit(std::u32string text) = 0;
};

}  // namespace imfw
