// RosPinyin - Simplified Chinese pinyin IME for ReactOS
// SPDX-License-Identifier: MIT
//
// Shared Win32 window scaffolding for the M2 composition / candidate windows.
// The two UI classes are registered lazily on first use, never in DllMain.

#pragma once

#include <imfw/glyph_plane.hpp>

#include <windows.h>

#include <cstddef>  // std::size_t
#include <cstdint>  // std::intptr_t/uintptr_t: MinGW's windows.h does not pull it in

namespace imfw {
namespace ui {

// Shared Win32 window scaffolding for the composition / candidate / toolbar
// windows. Window classes are registered lazily on first use, never in
// DllMain, with per-IME names supplied by the Scheme.

// Pick the first installed CJK-capable face from a candidate list, verifying
// with GetTextFaceW because GDI silently substitutes missing faces. Returns a
// system-default font when none of the candidates is present.
HFONT CreateUiFont(int pixel_height, bool bold = false);

// L1 font fallback: pick a CJK-capable face for UI labels / native child
// controls. RoseSymbol (first in CreateUiFont's list) only subsets the symbol
// page and renders Chinese captions as tofu, so it is LAST here. Returns
// nullptr when no candidate resolved; callers fall back to CreateUiFont().
HFONT CreateUiTextFont(int pixel_height);

// M6: report whether the bundled RoseSymbol font actually resolved. When it
// is missing the exotic key faces (Runic/IPA/cards/mahjong/music) fall back to
// a face with no glyphs and render blank. The soft keyboard appends a visible
// marker to its caption so a user is not left guessing. Result is cached for
// the process lifetime: font installation takes effect only after a reboot.
bool RoseSymbolFontAvailable();

// Idempotent per class name: registers a window class once per process even
// when two assembled IME DLLs are loaded at the same time (their Scheme
// supplies distinct class names).
bool RegisterUiWindowClass(HINSTANCE inst, const wchar_t* class_name);

// Window-operation counters. One composition of n letters used to issue 3
// SetWindowPos/ShowWindow/invalidate sets per keystroke (the notify storm
// from IMM32 plus our own unconditional repaint), which is what the user
// perceives as the composition window jumping. These counters let a trace
// line state how many of those calls actually changed something.
struct UiStats {
    unsigned place_calls = 0;    // apply_geometry() invocations
    unsigned place_changes = 0;  // ...of which the geometry really changed
    unsigned show_real = 0;      // ShowWindow(SW_SHOW*) that were not a no-op
    unsigned invalidates = 0;    // InvalidateRect() calls
};

UiStats ui_stats();

// X3-b (P1): per-session counters. Defined in ui_session_context.hpp; forward
// declared here so a window can point at the runtime it belongs to without this
// header pulling in the whole context.
struct UiRuntime;

// Base class owning one topmost, no-activate popup window. Window creation is
// driven by ensure_created(); destruction happens in the destructor or when
// Windows sends WM_CLOSE/WM_DESTROY.
class UiWindow {
public:
    UiWindow() = default;
    UiWindow(const UiWindow&) = delete;
    UiWindow& operator=(const UiWindow&) = delete;
    virtual ~UiWindow();

    // `width`/`height` are WINDOW rect dimensions. Callers that need a real
    // caption (the soft keyboard) must AdjustWindowRectEx themselves and pass
    // a matching style/ex-style pair; the defaults keep the old popup look.
    bool ensure_created(HINSTANCE inst, const wchar_t* class_name,
                        const wchar_t* window_name, int width, int height,
                        DWORD style = WS_POPUP,
                        DWORD ex_style = WS_EX_TOOLWINDOW | WS_EX_TOPMOST |
                                         WS_EX_NOACTIVATE);
    void show();
    void hide();
    void move_to(int x, int y);

    // Place and size at once, skipping the Win32 call when nothing changed.
    // "Changed" is compared against what was last applied, not against the
    // requested values, so repeated identical updates cost nothing.
    void apply_geometry(int x, int y, int width, int height);

    bool visible() const noexcept { return hwnd_ != nullptr && visible_; }

    // X3-b (P1): the runtime this window's counters belong to. Unbound windows
    // report to the process runtime, which is what the single-IME Win32 product
    // uses; a per-session runtime is bound by bind_ui_runtime().
    void bind_runtime(UiRuntime* runtime) noexcept { runtime_ = runtime; }
    UiRuntime* bound_runtime() const noexcept { return runtime_; }

    HWND handle() const noexcept { return hwnd_; }
    int width() const noexcept { return width_; }
    int height() const noexcept { return height_; }

    // Public because RegisterUiWindowClasses() installs it as the class proc.
    static LRESULT CALLBACK wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);

protected:
    virtual void on_paint(HDC dc, const RECT& client) = 0;

    // M6/P9: hit-test hook. The base class dispatches WM_LBUTTONDOWN/
    // WM_RBUTTONDOWN here with client-local coordinates; the default ignores
    // them so the existing read-only popups need no change. A clickable
    // toolbar/soft-keyboard overrides this to act on the button under (x,y).
    virtual void on_click(int /*x*/, int /*y*/, bool /*right_button*/) {}

    // 2026-12-17 (soft-keyboard "其他" dropdown): a popup menu opened from
    // WM_LBUTTONDOWN still has the left button held when TrackPopupMenu enters
    // its modal loop. The subsequent button-up is consumed by the menu as a
    // selection, so a plain click auto-picks whatever item sits under the
    // cursor (the bottom row, "希伯来"). The base dispatches WM_LBUTTONUP here
    // so a clickable window can defer menu popups until the button is released.
    // Coordinates are CLIENT-relative. Default is a no-op: every other window
    // (including the native-drag toolbar, whose button-up is swallowed by the
    // modal caption-drag loop) keeps its existing behaviour.
    virtual void on_left_up(int /*x*/, int /*y*/) {}

    // S2 R2: hit-test hook for a draggable window. Coordinates are CLIENT-relative
    // (converted from WM_NCHITTEST's screen point). Return true and set *hit to
    // a Win32 HT_* code to override; return false to keep the default (HTCLIENT).
    // A toolbar returns HTCAPTION on its background so the system drags it, but
    // HTCLIENT on a button so clicks still reach on_click().
    virtual bool on_hit_test(int /*x*/, int /*y*/, int* /*hit*/) const {
        return false;
    }

    // 2026-12-02: opt-in OS-native dragging. The toolbar overrides this so a
    // left press anywhere (icons included) starts the system caption drag;
    // a short press is still dispatched as a button click. Other popups keep
    // the default behaviour.
    virtual bool draggable_by_client() const { return false; }

    // Called after the user drags the window (WM_MOVE). Overriders can stop
    // auto-docking; the default ignores it.
    virtual void on_user_move() {}

    // S2 R9: timer hook for polling physical keyboard state while the soft
    // keyboard is visible. The default ignores every timer.
    virtual void on_timer(int /*id*/) {}

    // S2 R13: WM_CLOSE from a real caption's system close button. The base
    // does nothing (DefWindowProc destroys the window); a persistent popup
    // should override this and hide itself instead so show() can reuse it.
    virtual void on_close() {}

    static UiWindow* from_handle(HWND hwnd);

    // P1 [全] mode: draw one UTF-16 line by splitting it into WenJin plane
    // runs and selecting the matching cached font per run. When `full_glyph`
    // is false this is byte-for-byte the old single-font TextOutW path.
    // Returns the advance width actually drawn (used to advance x between
    // composition segments). Only call with a live HDC (WM_PAINT or measure).
    int draw_text_runs(HDC dc, int x, int y, const wchar_t* text,
                       std::size_t len, bool full_glyph);

    // L1 font fallback: draw/measure a short UI-label string with a CJK-capable
    // face. RoseSymbol (the baseline font_) covers soft-key glyphs but not the
    // Chinese tab captions / settings labels, so those must not share font_.
    // Never use this for symbol-page key faces -- those need RoseSymbol.
    int draw_ui_text(HDC dc, int x, int y, const wchar_t* text,
                     std::size_t len);
    int measure_ui_text(HDC dc, const wchar_t* text, std::size_t len);

    // Native child controls (settings dialog) need the same CJK face via
    // WM_SETFONT. Returns nullptr only if no face resolved at all.
    HFONT ui_font() const noexcept { return ui_font_; }

    // M6: re-create the cached baseline + plane fonts at a new pixel height.
    // No-op when the window has not been created yet or the height is unchanged;
    // the caller (CandidateWindow) invalidates and re-measures afterwards.
    void set_font_pixel_height(int height);

    // Width of the same text with the same plane split, without drawing.
    int measure_text_runs(HDC dc, const wchar_t* text, std::size_t len,
                          bool full_glyph);

private:
    HFONT font_for_plane(imfw::WenJinPlane plane) const;

    // The runtime this window counts into: bound session runtime, else the
    // process one. Defined in ui_window.cpp where UiRuntime is complete.
    UiRuntime& runtime();

protected:
    // X3-b (P1): bump UiStats::invalidates on this window's runtime. Called by
    // the paint-driven windows so one counter covers every repaint request.
    // A member (not a free function) so the count follows the session.
    void note_invalidate();

    HWND hwnd_ = nullptr;
    UiRuntime* runtime_ = nullptr;      // null = process runtime

    HFONT font_ = nullptr;              // baseline / None-plane / numbering
    HFONT ui_font_ = nullptr;           // CJK-capable face for UI labels
    HFONT plane_fonts_[4] = {};         // indexed by WenJinPlane value (0 unused)
    int font_pixel_height_ = 16;        // M6: Settings::ui_font_size (+4 px)
    int width_ = 0;
    int height_ = 0;

private:
    bool visible_ = false;

    // Last geometry handed to SetWindowPos. -1/0 means "never applied", so the
    // first apply_geometry() always goes through.
    int applied_x_ = -1;
    int applied_y_ = -1;
    int applied_w_ = -1;
    int applied_h_ = -1;
};

}  // namespace ui
}  // namespace imfw
