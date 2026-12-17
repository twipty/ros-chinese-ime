// imfw — reusable IMM32 input-method framework for ReactOS
// SPDX-License-Identifier: MIT
// See LICENSE and NOTICE.txt at the repository root.
//
// M6/P9: the clickable soft keyboard. Page CONTENT comes from the platform-free
// soft_keyboard_data.hpp; this window only draws the QWERTY outline, the
// page tab strip and a close button, hit-tests clicks, and reports the chosen
// text through an emit handler. Like the toolbar it never touches an IMM32
// handle or a session itself.
//
// S2 R6–R10 (owner 2026-12-01 third rejection):
//   * every one of the 57 keys is live: printable keys emit their (possibly
//     case-folded) symbol, function keys send a real virtual key;
//   * a short timer mirrors the physical Caps/Shift and pressed key onto the
//     drawn keyboard, so hardware and software stay in sync.
//
// S2 R13 (owner 2026-12-01 fourth rejection): the earlier "title bar" was a
// strip painted inside a WS_POPUP client area, so there was no real system
// caption and no system close button. The window now uses WS_CAPTION |
// WS_SYSMENU; the 13 page tabs occupy the top of the CLIENT area. A printable
// physical key while the keyboard is visible commits the symbol shown under
// that key on the selected page (R14).
//
// DEF-012 (2026-12-13): the pressed-key mirror was fed ONLY by a 60 ms poll of
// GetAsyncKeyState(), which is a per-thread-queue reading and therefore always
// 0 in this window's thread -- the drawn keyboard never showed a key held. The
// IME key path now reports each key to note_physical_key() (same thread, plain
// function call); the poll stays as the fallback for when no IME context is
// involved. See imfw/soft_key_press.hpp.

#pragma once

#include "ui_window.h"

#include "soft_keyboard_data.hpp"

#include <imfw/soft_key_press.hpp>

#include <windows.h>

#include <string>

namespace imfw {
namespace ui {

class SoftKeyboardWindow final : public UiWindow {
public:
    ~SoftKeyboardWindow() override;

    using EmitHandler = void (*)(void* context, const std::u32string& text);
    using VisibilityHandler = void (*)(void* context);

    void set_emit_handler(EmitHandler handler, void* context) noexcept {
        handler_ = handler;
        context_ = context;
    }

    // Called whenever the keyboard opens/closes so the toolbar keyboard icon
    // can be refreshed immediately (including after the caption's X).
    void set_visibility_handler(VisibilityHandler handler,
                                void* context) noexcept {
        visibility_handler_ = handler;
        visibility_context_ = context;
    }

    // Create (lazily, never in DllMain) above the toolbar/work area and start
    // the physical-key mirroring timer.
    void show(HINSTANCE inst, const wchar_t* class_name);

    // Stop the timer, hide the window. Replaces a bare hide() so a polling
    // timer can never survive a toolbar/keyboard close.
    void dismiss();

    SoftKeyPage page() const noexcept { return page_; }

    // R15: the toolbar's right-click category menu selects a page directly,
    // whether the keyboard is already visible or is about to be opened.
    void select_page(int page_index);

    // DEF-012: the IME key path reports every physical key it sees. This is the
    // ONLY source that works while the focus sits in the target edit control
    // (see imfw/soft_key_press.hpp for why polling cannot). `down` false means
    // key-up; keys with no soft counterpart are ignored by note_key().
    void note_physical_key(UINT vk, bool down);

    // R14: resolve a physical VK to the symbol currently shown under that key
    // on the selected page. Ctrl/Alt, modifiers and function keys are not
    // mapped (they must keep their normal IME/application behaviour).
    bool symbol_for_vk(UINT vk, std::u32string* out) const;

    // 2026-12-01 UI-ICON-SPEC.md: active tab colour comes from the assembled
    // Scheme; default is RosePinyin #B80259.
    void set_accent(COLORREF accent) noexcept {
        accent_ = accent;
        if (hwnd_ != nullptr) InvalidateRect(hwnd_, nullptr, TRUE);
    }

protected:
    void on_paint(HDC dc, const RECT& client) override;
    void on_click(int x, int y, bool right_button) override;
    // 2026-12-17: the "其他" dropdown is armed on button-down and popped on
    // button-up, so the release cannot be swallowed by TrackPopupMenu as a
    // selection (which used to auto-pick the bottom row, "希伯来").
    void on_left_up(int x, int y) override;
    void on_user_move() override;
    void on_timer(int id) override;
    void on_close() override;

private:
    static constexpr int kPollTimerId = 1;

    // 2026-12-06: paint the whole grid once into an offscreen bitmap and let
    // WM_PAINT be a single BitBlt. Under ReactOS + TCG a full grid costs
    // ~118 ms of TextOut/GetTextExtent work; the 60 ms physical-key poll can
    // invalidate faster than that, so the window never caught up and looked
    // half-drawn. Caching turns every repaint into a ~1 ms blit.
    void paint_grid(HDC dc, const RECT& client);
    bool ensure_cache(const RECT& client);
    void release_cache();

    RECT slot_rect(std::size_t slot) const;
    RECT tab_rect(int page_index) const;

    bool hit_key(int x, int y, std::size_t* slot) const;
    bool hit_tab(int x, int y, int* tab_cell) const;
    void show_other_menu();
    void emit_slot(std::size_t slot);
    void send_virtual_key(SoftKeyVirtualKey key);

    void poll_physical_state();
    SoftKeyCase current_case() const;
    int physical_key_slot() const;

    EmitHandler handler_ = nullptr;
    void* context_ = nullptr;
    VisibilityHandler visibility_handler_ = nullptr;
    void* visibility_context_ = nullptr;
    HINSTANCE inst_ = nullptr;
    COLORREF accent_ = RGB(0xB8, 0x02, 0x59);
    SoftKeyPage page_ = SoftKeyPage::Punctuation;
    bool timer_running_ = false;
    // 2026-12-17: true while a left press started on the "其他" tab and has
    // not yet been released. Cleared on up / dismiss so a stale arm can never
    // pop the menu on an unrelated release.
    bool other_tab_armed_ = false;
    // DEF-012: the explicit press reported by the IME key path. It wins over
    // the polling scan below while fresh (500 ms) and then yields, so a lost
    // key-up heals itself.
    SoftKeyPress press_;
    // Last mirrored state; -1 = no physical key currently held.
    int pressed_slot_ = -1;
    SoftKeyCase drawn_case_ = SoftKeyCase::Lower;

    HDC cache_dc_ = nullptr;
    HBITMAP cache_bmp_ = nullptr;
    int cache_w_ = 0;
    int cache_h_ = 0;
    bool cache_valid_ = false;
    SoftKeyPage cache_page_ = SoftKeyPage::Punctuation;
    SoftKeyCase cache_case_ = SoftKeyCase::Lower;
    int cache_pressed_ = -1;
    COLORREF cache_accent_ = 0;
    int cache_font_height_ = 0;
};

}  // namespace ui
}  // namespace imfw
