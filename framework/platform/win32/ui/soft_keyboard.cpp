// imfw — reusable IMM32 input-method framework for ReactOS
// SPDX-License-Identifier: MIT
// See LICENSE and NOTICE.txt at the repository root.
//
// See soft_keyboard.h. The window has a REAL Win32 caption (WS_CAPTION |
// WS_SYSMENU), so the close button and caption drag are system-provided. The
// client area is a two-row, 9-column tab strip (17 page tabs + an "其他"
// dropdown) plus a full QWERTY key body where each printable key shows its
// physical label (small, top-left) and the current page symbol (large, below).
// Function keys send real VK events, and a timer mirrors Caps/Shift plus the
// held physical key onto the drawn keys.
// Page contents come from soft_keyboard_data.hpp. Painting and
// hit-testing both call slot_rect()/tab_rect(), so a click can never land on
// a different key than the glyph the user sees.

#include "soft_keyboard.h"

#include <windows.h>

// DEF-012 diagnostic: this window decides whether a physical key is mirrored,
// and "decided not to" is exactly the state that was invisible from the outside
// for a whole round. trace_line.h is the module's one writer (inert unless the
// trace preset defines ROSPINYIN_TRACE); imm32/ is already on this target's
// private include path.
#include "trace_line.h"

#include <cstdint>
#include <cwchar>
#include <string>

// OS-free VK table (DEF-010): the mapping and scan list live in a host-testable
// header; this TU only pins the numeric values to the real Win32 macros and
// delegates. Silence any drift between the two at compile time.
#include "soft_keyboard_vk_win32.hpp"

namespace imfw {
namespace ui {
namespace {

namespace SVK = soft_key_vk;
static_assert(SVK::Back == VK_BACK, "VK_BACK drift");
static_assert(SVK::Tab == VK_TAB, "VK_TAB drift");
static_assert(SVK::Return == VK_RETURN, "VK_RETURN drift");
static_assert(SVK::Shift == VK_SHIFT, "VK_SHIFT drift");
static_assert(SVK::Capital == VK_CAPITAL, "VK_CAPITAL drift");
static_assert(SVK::Escape == VK_ESCAPE, "VK_ESCAPE drift");
static_assert(SVK::Space == VK_SPACE, "VK_SPACE drift");
static_assert(SVK::Insert == VK_INSERT, "VK_INSERT drift");
static_assert(SVK::Delete == VK_DELETE, "VK_DELETE drift");
static_assert(SVK::LShift == VK_LSHIFT, "VK_LSHIFT drift");
static_assert(SVK::RShift == VK_RSHIFT, "VK_RSHIFT drift");
static_assert(SVK::Oem1 == VK_OEM_1, "VK_OEM_1 drift");
static_assert(SVK::OemPlus == VK_OEM_PLUS, "VK_OEM_PLUS drift");
static_assert(SVK::OemComma == VK_OEM_COMMA, "VK_OEM_COMMA drift");
static_assert(SVK::OemMinus == VK_OEM_MINUS, "VK_OEM_MINUS drift");
static_assert(SVK::OemPeriod == VK_OEM_PERIOD, "VK_OEM_PERIOD drift");
static_assert(SVK::Oem2 == VK_OEM_2, "VK_OEM_2 drift");
static_assert(SVK::Oem3 == VK_OEM_3, "VK_OEM_3 drift (backquote)");
static_assert(SVK::Oem4 == VK_OEM_4, "VK_OEM_4 drift");
static_assert(SVK::Oem5 == VK_OEM_5, "VK_OEM_5 drift");
static_assert(SVK::Oem6 == VK_OEM_6, "VK_OEM_6 drift");
static_assert(SVK::Oem7 == VK_OEM_7, "VK_OEM_7 drift");

// R10/R23: larger keys and a clear gap between the physical key name and the
// current page value. The row stays 30 half-units in the data layer; the
// pixel scale grows so the window and every key widen proportionally and the
// 25-page tab grid has room for readable short names.
constexpr int kHalfUnit = 20;         // was 14
constexpr int kKeyboardUnits = 30;
constexpr int kSlotGapX = 3;
constexpr int kSlotHeight = 34;       // was 24
constexpr int kRowPitch = 39;         // was 28
constexpr int kMargin = 8;
constexpr int kScreenMargin = 8;
constexpr int kPollIntervalMs = 60;

constexpr int kKeyboardWidth = kKeyboardUnits * kHalfUnit + 2 * kMargin;
constexpr int kBodyHeight = kSoftKeyRowCount * kRowPitch -
                            (kRowPitch - kSlotHeight) + kMargin;

// 2026-12-06: owner wants the tab strip reduced to TWO rows of NINE shorter
// tabs. The 17 common pages stay visible; the remaining 8 are reached via
// the "其他" dropdown occupying the 18th cell. Painting and hit-testing
// share tab_rect(), including the pseudo index kOtherTabIndex.
constexpr int kTabsPerRow = 9;
constexpr int kTabRows = 2;
static_assert(kSoftKeyTabCellCount == kTabsPerRow * kTabRows,
              "tab cells must fill exactly two rows");
static_assert(kSoftKeyPageCount > kOtherTabIndex, "other is not a page");
constexpr int kTabGapX = 3;
constexpr int kTabGapY = 2;
constexpr int kTabTop = 2;
constexpr int kTabHeight = 22;
constexpr int kTabStripHeight = kTabTop + kTabRows * kTabHeight +
                                (kTabRows - 1) * kTabGapY + 3;
constexpr int kTabWidth = (kKeyboardWidth - 2 * kMargin -
                           (kTabsPerRow - 1) * kTabGapX) /
                          kTabsPerRow;
constexpr int kClientHeight = kTabStripHeight + kBodyHeight;

// R13: a native caption. NOACTIVATE stays: clicking a key must not move the
// input focus away from the document that receives the WM_IME_CHAR messages.
constexpr DWORD kWindowStyle = WS_POPUP | WS_CAPTION | WS_SYSMENU |
                               WS_CLIPSIBLINGS;
constexpr DWORD kWindowExStyle = WS_EX_TOOLWINDOW | WS_EX_TOPMOST |
                                 WS_EX_NOACTIVATE;
std::wstring window_title(SoftKeyPage page) {
    const wchar_t* name = soft_key_page_name(page);
    return std::wstring(L"Rose软键盘-") +
           (name != nullptr ? name : L"");
}

// M6: when the bundled RoseSymbol font is missing, exotic key faces render
// blank. Append a visible caption marker instead of failing silently. The
// base window_title() format is pinned by check_m1, so keep it untouched and
// add the suffix only at the point where the caption is actually set.
std::wstring effective_window_title(SoftKeyPage page) {
    std::wstring title = window_title(page);
    if (!RoseSymbolFontAvailable()) {
        title += L" [符号字体缺失·请重新安装]";
    }
    return title;
}

std::wstring utf32_to_wide(const char32_t* text) {
    std::wstring out;
    if (text == nullptr) return out;
    for (const char32_t* p = text; *p != 0; ++p) {
        const char32_t cp = *p;
        if (cp <= 0xFFFF) {
            out.push_back(static_cast<wchar_t>(cp));
        } else {
            const std::uint32_t v = static_cast<std::uint32_t>(cp) - 0x10000u;
            out.push_back(static_cast<wchar_t>(0xD800u + (v >> 10)));
            out.push_back(static_cast<wchar_t>(0xDC00u + (v & 0x3FFu)));
        }
    }
    return out;
}

// Win32 VK -> platform-free physical key. The full table (DEF-008 letters +
// DEF-010 digits/OEM/function keys) now lives in the OS-free header so the
// host can pin it; this TU is a thin delegate. See soft_keyboard_vk_win32.hpp.
SoftKeyPhysicalKey physical_from_vk(int vk) {
    return soft_key_physical_from_vk(vk);
}

int vk_from_virtual_key(SoftKeyVirtualKey key) {
    switch (key) {
    case SoftKeyVirtualKey::Backspace: return VK_BACK;
    case SoftKeyVirtualKey::Tab:       return VK_TAB;
    case SoftKeyVirtualKey::CapsLock:  return VK_CAPITAL;
    case SoftKeyVirtualKey::Enter:     return VK_RETURN;
    case SoftKeyVirtualKey::Shift:     return VK_LSHIFT;
    case SoftKeyVirtualKey::RightShift:return VK_RSHIFT;
    case SoftKeyVirtualKey::Insert:    return VK_INSERT;
    case SoftKeyVirtualKey::Delete:    return VK_DELETE;
    case SoftKeyVirtualKey::Escape:    return VK_ESCAPE;
    default:                           return 0;
    }
}

}  // namespace

// ---------------------------------------------------------------------------
// Geometry: painting and hit-testing share these rects.
// ---------------------------------------------------------------------------

RECT SoftKeyboardWindow::tab_rect(int tab_cell) const {
    if (tab_cell < 0 || tab_cell >= kSoftKeyTabCellCount)
        return RECT{0, 0, 0, 0};
    const int row = tab_cell / kTabsPerRow;
    const int local = tab_cell % kTabsPerRow;
    const int in_row = kTabsPerRow;  // 2 x 9 is a full rectangle
    const int used = in_row * kTabWidth + (in_row - 1) * kTabGapX;
    const int left = kMargin + (kKeyboardWidth - 2 * kMargin - used) / 2 +
                     local * (kTabWidth + kTabGapX);
    const int top = kTabTop + row * (kTabHeight + kTabGapY);
    return RECT{left, top, left + kTabWidth, top + kTabHeight};
}

RECT SoftKeyboardWindow::slot_rect(std::size_t slot) const {
    const SoftKeySlot* s = soft_key_slot(slot);
    if (s == nullptr) return RECT{0, 0, 0, 0};
    const int left = kMargin + s->x * kHalfUnit;
    const int top = kTabStripHeight + kMargin + s->row * kRowPitch;
    return RECT{left, top,
                left + s->width * kHalfUnit - kSlotGapX,
                top + kSlotHeight};
}

bool SoftKeyboardWindow::hit_key(int x, int y, std::size_t* slot) const {
    for (std::size_t i = 0; i < kSoftKeySlotCount; ++i) {
        const RECT cell = slot_rect(i);
        if (x >= cell.left && x < cell.right && y >= cell.top &&
            y < cell.bottom) {
            if (slot != nullptr) *slot = i;
            return true;
        }
    }
    return false;
}

bool SoftKeyboardWindow::hit_tab(int x, int y, int* tab_cell) const {
    // Hit the exact rect of every row, including the "其他" pseudo cell.
    // A y-band shortcut previously made the second row unreliable.
    for (int i = 0; i < kSoftKeyTabCellCount; ++i) {
        const RECT cell = tab_rect(i);
        if (x >= cell.left && x < cell.right && y >= cell.top &&
            y < cell.bottom) {
            if (tab_cell != nullptr) *tab_cell = i;
            return true;
        }
    }
    return false;
}

// ---------------------------------------------------------------------------
// Lifecycle
// ---------------------------------------------------------------------------

void SoftKeyboardWindow::show(HINSTANCE inst, const wchar_t* class_name) {
    if (class_name == nullptr) return;
    inst_ = inst;
    // ensure_created() takes WINDOW rect dimensions. With a caption the
    // client is smaller, so expand by the non-client border before creating.
    RECT adjusted{0, 0, kKeyboardWidth, kClientHeight};
    AdjustWindowRectEx(&adjusted, kWindowStyle, FALSE, kWindowExStyle);
    const int window_w = adjusted.right - adjusted.left;
    const int window_h = adjusted.bottom - adjusted.top;
    const bool was_visible = visible();
    const std::wstring title = effective_window_title(page_);
    if (!ensure_created(inst, class_name, title.c_str(), window_w, window_h,
                        kWindowStyle, kWindowExStyle)) {
        return;
    }
    SetWindowTextW(hwnd_, title.c_str());

    RECT work{};
    int left = 0, bottom = 0;
    if (SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0) &&
        work.right > work.left && work.bottom > work.top) {
        left = work.left;
        bottom = work.bottom;
    } else {
        bottom = GetSystemMetrics(SM_CYSCREEN);
    }
    // Leave room for the floating toolbar docked at the bottom-right.
    const int x = left + kScreenMargin;
    int y = bottom - window_h - 48;
    if (y < kScreenMargin) y = kScreenMargin;
    apply_geometry(x, y, window_w, window_h);
    UiWindow::show();

    if (!timer_running_ && hwnd_ != nullptr) {
        if (SetTimer(hwnd_, kPollTimerId, kPollIntervalMs, nullptr) != 0) {
            timer_running_ = true;
        }
    }
    poll_physical_state();
    // Pre-rasterise with the final mirrored state while the window has not
    // yet processed its first WM_PAINT: the visible repaint is then one blit
    // instead of ~118 ms of per-key TextOut/GetTextExtent work.
    RECT client{};
    if (GetClientRect(hwnd_, &client)) ensure_cache(client);
    // The IMM32 thread's message queue can delay an asynchronous WM_PAINT by
    // seconds under TCG, leaving a white rectangle long after the keyboard
    // was toggled on. With the page already cached, force one synchronous
    // paint here: show() returns with the grid actually visible.
    InvalidateRect(hwnd_, nullptr, FALSE);
    UpdateWindow(hwnd_);
    if (!was_visible && visibility_handler_ != nullptr) {
        visibility_handler_(visibility_context_);
    }
}

void SoftKeyboardWindow::dismiss() {
    const bool was_visible = visible();
    if (timer_running_ && hwnd_ != nullptr) {
        KillTimer(hwnd_, kPollTimerId);
        timer_running_ = false;
    }
    pressed_slot_ = -1;
    // 2026-12-17: a dropdown armed before the keyboard closed must not fire on
    // a later, unrelated button-up.
    other_tab_armed_ = false;
    // DEF-012: forget the explicit press too, or the next show() would paint a
    // key held for up to kExplicitFreshMs after the keyboard was closed.
    press_.reset();
    UiWindow::hide();
    if (was_visible && visibility_handler_ != nullptr) {
        visibility_handler_(visibility_context_);
    }
}

void SoftKeyboardWindow::on_close() { dismiss(); }

void SoftKeyboardWindow::on_user_move() {
    // The window is dragged by its native caption; nothing else to do.
}

// ---------------------------------------------------------------------------
// Input
// ---------------------------------------------------------------------------

void SoftKeyboardWindow::send_virtual_key(SoftKeyVirtualKey key) {
    const int vk = vk_from_virtual_key(key);
    if (vk == 0) return;
    keybd_event(static_cast<BYTE>(vk), 0, 0, 0);
    keybd_event(static_cast<BYTE>(vk), 0, KEYEVENTF_KEYUP, 0);
}

void SoftKeyboardWindow::emit_slot(std::size_t slot) {
    const int index = soft_key_entry_index(page_, slot);
    if (index >= 0) {
        const SoftKeyEntry* entry =
            soft_key_at(page_, static_cast<std::size_t>(index));
        if (entry == nullptr || entry->text == nullptr) return;
        const std::u32string text = soft_key_entry_text(entry, current_case());
        if (handler_ != nullptr) handler_(context_, text);
        return;
    }
    // R6: a function key is not a dead outline — it sends a real key event.
    const SoftKeyVirtualKey vk = soft_key_virtual_key(slot);
    if (vk != SoftKeyVirtualKey::None) send_virtual_key(vk);
}

bool SoftKeyboardWindow::symbol_for_vk(UINT vk, std::u32string* out) const {
    if (!visible()) return false;
    // System/modifier keys are never symbol keys. Ctrl/Alt combos must keep
    // reaching the application (and the framework's own Ctrl+Shift shortcuts).
    // Space stays a candidate-selection/editing key; the drawn space key is
    // still clickable.
    if (vk == VK_CONTROL || vk == VK_LCONTROL || vk == VK_RCONTROL ||
        vk == VK_MENU || vk == VK_LMENU || vk == VK_RMENU ||
        vk == VK_SHIFT || vk == VK_LSHIFT || vk == VK_RSHIFT ||
        vk == VK_CAPITAL || vk == VK_SPACE) {
        return false;
    }
    const SoftKeyPhysicalKey physical = physical_from_vk(static_cast<int>(vk));
    if (physical == SoftKeyPhysicalKey::None) return false;
    const int slot = soft_key_slot_for_physical(physical);
    if (slot < 0) return false;
    const int index = soft_key_entry_index(page_, static_cast<std::size_t>(slot));
    if (index < 0) return false;
    const SoftKeyEntry* entry =
        soft_key_at(page_, static_cast<std::size_t>(index));
    if (entry == nullptr || entry->text == nullptr) return false;
    // Use the same entry text as a mouse click: upper pages with an explicit
    // alt_text (kana, Chinese numerals, Latin special, ...) must emit exactly
    // the glyph painted on the key, not a case-conversion approximation.
    const std::u32string text = soft_key_entry_text(entry, current_case());
    if (text.empty()) return false;
    if (out != nullptr) *out = text;
    return true;
}

void SoftKeyboardWindow::select_page(int page_index) {
    if (page_index < 0 || page_index >= kSoftKeyPageCount) return;
    page_ = static_cast<SoftKeyPage>(page_index);
    if (hwnd_ != nullptr) {
        const std::wstring title = effective_window_title(page_);
        SetWindowTextW(hwnd_, title.c_str());
        InvalidateRect(hwnd_, nullptr, TRUE);
        note_invalidate();
    }
}

void SoftKeyboardWindow::show_other_menu() {
    HMENU menu = CreatePopupMenu();
    if (menu == nullptr || hwnd_ == nullptr) {
        if (menu != nullptr) DestroyMenu(menu);
        return;
    }
    // ReactOS silently stopped painting menu items once command IDs climb
    // past a small threshold (observed: base 200 -> only 8/12 items painted,
    // base 100 -> only 10/12). Start at 1 so all 12 IDs stay in 1..12 and
    // every label is drawn. Window command IDs 1..12 are unused here: this
    // is a private popup handled entirely by TrackPopupMenu's return value.
    constexpr UINT kOtherCommandBase = 1;
    for (int i = kPrimarySoftKeyPageCount; i < kSoftKeyPageCount; ++i) {
        const wchar_t* label = soft_key_tab_label(i);
        AppendMenuW(menu, MF_STRING,
                    kOtherCommandBase + (i - kPrimarySoftKeyPageCount),
                    label != nullptr ? label : L"");
    }
    const RECT cell = tab_rect(kOtherTabIndex);
    POINT pt{cell.left, cell.bottom};
    ClientToScreen(hwnd_, &pt);
    // The soft keyboard docks at the bottom of the work area. A downward
    // popup would be clipped by the screen edge (only 7 of 12 pages visible),
    // so grow it upward from the button's bottom edge instead.
    const UINT cmd = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_BOTTOMALIGN,
                                    pt.x, pt.y, 0, hwnd_, nullptr);
    DestroyMenu(menu);
    if (cmd >= kOtherCommandBase &&
        cmd < kOtherCommandBase +
                  (kSoftKeyPageCount - kPrimarySoftKeyPageCount)) {
        select_page(kPrimarySoftKeyPageCount + (cmd - kOtherCommandBase));
    }
}

void SoftKeyboardWindow::on_click(int x, int y, bool right_button) {
    if (right_button) {
        dismiss();
        return;
    }
    int tab_cell = -1;
    if (hit_tab(x, y, &tab_cell)) {
        if (tab_cell == kOtherTabIndex) {
            // 2026-12-17: arm only. Popping TrackPopupMenu here keeps the left
            // button held, so its eventual release is consumed by the menu as
            // a selection -- a plain click auto-picked the bottom row
            // ("希伯来"). Defer to on_left_up, where the button is already up.
            other_tab_armed_ = true;
        } else {
            select_page(tab_cell);
        }
        return;
    }
    std::size_t slot = 0;
    if (hit_key(x, y, &slot)) emit_slot(slot);
}

void SoftKeyboardWindow::on_left_up(int x, int y) {
    // Only a press that began on "其他" arms the menu. Requiring the release
    // point to still be inside that cell means a press-and-drag away cannot
    // pop a stale menu, matching normal button semantics.
    if (!other_tab_armed_) return;
    other_tab_armed_ = false;
    int tab_cell = -1;
    if (hit_tab(x, y, &tab_cell) && tab_cell == kOtherTabIndex) {
        show_other_menu();
    }
}

// No on_hit_test() override: the native caption owns HTCAPTION/HTCLOSE and
// UiWindow now forwards unhandled WM_NCHITTEST to DefWindowProcW.

// ---------------------------------------------------------------------------
// Physical keyboard mirroring (R9)
// ---------------------------------------------------------------------------

SoftKeyCase SoftKeyboardWindow::current_case() const {
    const bool caps_on = (GetKeyState(VK_CAPITAL) & 1u) != 0;
    const bool shift_down =
        (GetAsyncKeyState(VK_LSHIFT) & static_cast<short>(0x8000)) != 0 ||
        (GetAsyncKeyState(VK_RSHIFT) & static_cast<short>(0x8000)) != 0;
    return (caps_on != shift_down) ? SoftKeyCase::Upper : SoftKeyCase::Lower;
}

int SoftKeyboardWindow::physical_key_slot() const {
    // Scan the physical keys that have a soft counterpart. First held key
    // wins; a modifier is checked after the letter/digit it may modify.
    // The sequence is the OS-free kSoftKeyPhysicalScanVks table (DEF-010: its
    // first entry is VK_OEM_3=0xC0, not ASCII 0x60).
    //
    // DEF-012: this stays as the FALLBACK only. It reads GetAsyncKeyState(),
    // which is per calling thread's message queue, so it is correct exactly
    // when this thread does receive keyboard messages (no IME context, e.g.
    // the keyboard opened from a foreign session). The explicit path below is
    // the primary source -- do not "simplify" this away.
    for (const int vk : kSoftKeyPhysicalScanVks) {
        if ((GetAsyncKeyState(vk) & static_cast<short>(0x8000)) == 0) continue;
        const SoftKeyPhysicalKey physical = physical_from_vk(vk);
        if (physical == SoftKeyPhysicalKey::None) continue;
        const int slot = soft_key_slot_for_physical(physical);
        if (slot >= 0) return slot;
    }
    return -1;
}

void SoftKeyboardWindow::note_physical_key(UINT vk, bool down) {
    // Hidden keyboard: dismiss() already forgot the state, and a press arriving
    // now must not survive into the next show(). visible() is a bool read.
    if (!visible()) {
        IMFW_TRACE("softkeypress vk=").h(vk).s(" down=").d(down ? 1 : 0)
            .s(" hidden -> ignore");
        return;
    }
    const int slot = soft_key_mirror_slot_for_vk(static_cast<int>(vk));
    const std::uint32_t now = static_cast<std::uint32_t>(GetTickCount());
    press_.note_key(slot, down, now);
    // Repaint only when the DRAWN state actually changes: this runs on every
    // keystroke, and a full grid repaint under TCG is ~1 ms of blit plus a
    // cached raster (see the cache note in soft_keyboard.h).
    const int pressed = press_.slot(now);
    IMFW_TRACE("softkeypress vk=").h(vk).s(" down=").d(down ? 1 : 0)
        .s(" slot=").d(slot).s(" drawn=").d(pressed);
    if (pressed == pressed_slot_) return;
    pressed_slot_ = pressed;
    if (hwnd_ != nullptr) {
        InvalidateRect(hwnd_, nullptr, TRUE);
        note_invalidate();
    }
}

void SoftKeyboardWindow::poll_physical_state() {
    const SoftKeyCase key_case = current_case();
    // DEF-012: an explicit answer from the IME key path wins while it is fresh
    // (500 ms); afterwards, or when there was none, the polling scan decides.
    // The arbitration itself lives in SoftKeyPress so the host can prove it.
    const std::uint32_t now = static_cast<std::uint32_t>(GetTickCount());
    const int pressed = press_.effective(physical_key_slot(), now);
    if (key_case == drawn_case_ && pressed == pressed_slot_) return;
    drawn_case_ = key_case;
    pressed_slot_ = pressed;
    if (hwnd_ != nullptr) {
        InvalidateRect(hwnd_, nullptr, TRUE);
        note_invalidate();
    }
}

void SoftKeyboardWindow::on_timer(int id) {
    if (id == kPollTimerId && visible()) poll_physical_state();
}

// ---------------------------------------------------------------------------
// Painting
// ---------------------------------------------------------------------------

SoftKeyboardWindow::~SoftKeyboardWindow() { release_cache(); }

void SoftKeyboardWindow::release_cache() {
    if (cache_bmp_ != nullptr) {
        DeleteObject(cache_bmp_);
        cache_bmp_ = nullptr;
    }
    if (cache_dc_ != nullptr) {
        DeleteDC(cache_dc_);
        cache_dc_ = nullptr;
    }
    cache_w_ = 0;
    cache_h_ = 0;
    cache_valid_ = false;
}

// First paint (or any state change) rasterises the grid once into the cached
// bitmap; every later WM_PAINT only blits it. See soft_keyboard.h for why.
bool SoftKeyboardWindow::ensure_cache(const RECT& client) {
    const int w = client.right - client.left;
    const int h = client.bottom - client.top;
    if (w <= 0 || h <= 0) return false;

    if (cache_dc_ == nullptr || cache_bmp_ == nullptr || w != cache_w_ ||
        h != cache_h_) {
        // Rebuild both together: a cached bitmap must never be deleted while
        // it is still selected into its DC.
        release_cache();
        HDC screen = GetDC(nullptr);
        if (screen == nullptr) return false;
        cache_dc_ = CreateCompatibleDC(screen);
        cache_bmp_ =
            cache_dc_ != nullptr ? CreateCompatibleBitmap(screen, w, h)
                                 : nullptr;
        ReleaseDC(nullptr, screen);
        if (cache_dc_ == nullptr || cache_bmp_ == nullptr) {
            release_cache();
            return false;
        }
        // Keep cache_bmp_ selected for the lifetime of the DC. Restoring the
        // previous 1x1 stock bitmap here makes every later BitBlt read blank.
        SelectObject(cache_dc_, cache_bmp_);
        cache_w_ = w;
        cache_h_ = h;
        cache_valid_ = false;
    }

    const SoftKeyCase key_case = current_case();
    const bool stale = !cache_valid_ || cache_page_ != page_ ||
                       cache_case_ != key_case ||
                       cache_pressed_ != pressed_slot_ ||
                       cache_accent_ != accent_ ||
                       cache_font_height_ != font_pixel_height_;
    if (!stale) return true;

    paint_grid(cache_dc_, client);
    cache_page_ = page_;
    cache_case_ = key_case;
    cache_pressed_ = pressed_slot_;
    cache_accent_ = accent_;
    cache_font_height_ = font_pixel_height_;
    cache_valid_ = true;
    return true;
}

void SoftKeyboardWindow::on_paint(HDC dc, const RECT& client) {
    if (ensure_cache(client)) {
        BitBlt(dc, client.left, client.top, cache_w_, cache_h_, cache_dc_, 0, 0,
               SRCCOPY);
        return;
    }
    // Offscreen DC unavailable (extreme memory pressure): keep the old
    // direct-paint behaviour rather than showing an empty keyboard.
    paint_grid(dc, client);
}

void SoftKeyboardWindow::paint_grid(HDC dc, const RECT& client) {
    FillRect(dc, &client,
             reinterpret_cast<HBRUSH>(GetStockObject(LTGRAY_BRUSH)));
    SetBkMode(dc, TRANSPARENT);

    // 2026-12-06: native title bar; a centred 2×7 strip of short-name tabs,
    // where the last cell is the "其他" dropdown holding the remaining pages.
    for (int i = 0; i < kSoftKeyTabCellCount; ++i) {
        const RECT cell = tab_rect(i);
        const bool is_other = i == kOtherTabIndex;
        const bool selected = is_other
                                  ? static_cast<int>(page_) >=
                                        kPrimarySoftKeyPageCount
                                  : static_cast<int>(page_) == i;
        FillRect(dc, &cell, reinterpret_cast<HBRUSH>(
                                GetStockObject(selected ? WHITE_BRUSH
                                                        : LTGRAY_BRUSH)));
        HPEN pen = CreatePen(PS_SOLID, 1,
                             selected ? accent_ : RGB(140, 140, 140));
        const HGDIOBJ old = SelectObject(dc, pen);
        Rectangle(dc, cell.left, cell.top, cell.right, cell.bottom);
        SelectObject(dc, old);
        DeleteObject(pen);
        const wchar_t* label = is_other ? L"其他" : soft_key_tab_label(i);
        if (label == nullptr || label[0] == L'\0') continue;
        const std::size_t len = std::char_traits<wchar_t>::length(label);
        // L1 font fallback: tab captions are Chinese UI labels, not key-face
        // symbols. RoseSymbol (baseline font_) has no CJK glyphs -> tofu.
        const int text_w = measure_ui_text(dc, label, len);
        int tx = cell.left + (cell.right - cell.left - text_w) / 2 -
                 (is_other ? 5 : 0);
        if (tx < cell.left) tx = cell.left;
        SetTextColor(dc, selected ? accent_ : RGB(60, 60, 60));
        draw_ui_text(dc, tx, cell.top + 2, label, len);
        if (is_other) {
            // A small GDI triangle: no font glyph dependency for the arrow.
            const int ax = tx + text_w + 4;
            const int ay = cell.top + 7;
            POINT tri[3] = {{ax, ay}, {ax + 6, ay}, {ax + 3, ay + 4}};
            HBRUSH old_brush = reinterpret_cast<HBRUSH>(
                SelectObject(dc, GetStockObject(
                                     selected ? BLACK_BRUSH : GRAY_BRUSH)));
            Polygon(dc, tri, 3);
            SelectObject(dc, old_brush);
        }
    }
    // 2026-12-02: the page-name/sample line between the tabs and the keys is
    // gone (owner: "标签和按键区之间的标题可以去掉"). The selected tab is
    // already highlighted; the window caption carries the title.

    // Keys: physical name small at the top-left, current page value large
    // below it. The gap makes the two meanings readable at a glance.
    HPEN key_pen = CreatePen(PS_SOLID, 1, RGB(110, 110, 110));
    const HGDIOBJ old_pen = SelectObject(dc, key_pen);
    for (std::size_t slot = 0; slot < kSoftKeySlotCount; ++slot) {
        const RECT cell = slot_rect(slot);
        const int index = soft_key_entry_index(page_, slot);
        const bool pressed = static_cast<int>(slot) == pressed_slot_;
        FillRect(dc, &cell, reinterpret_cast<HBRUSH>(GetStockObject(
                                pressed ? GRAY_BRUSH
                                        : (index < 0 ? LTGRAY_BRUSH
                                                     : WHITE_BRUSH))));
        Rectangle(dc, cell.left, cell.top, cell.right, cell.bottom);

        const char32_t* physical = soft_key_label(slot);
        const bool function_key = index < 0;
        // 2026-12-06: function-key names are fixed identifiers (Tab, Shift,
        // Bksp, ...). Never case-fold them with Caps/Shift; force the first
        // letter upper-case and paint them in the IME accent colour.
        std::u32string physical_u32 =
            function_key ? soft_key_literal(physical)
                         : soft_key_case_text(physical, current_case());
        if (function_key && !physical_u32.empty())
            physical_u32[0] = soft_key_upper_char(physical_u32[0]);
        const std::wstring physical_label = utf32_to_wide(physical_u32.c_str());
        if (function_key) {
            // Function key: one centered label, still fully live on click.
            if (!physical_label.empty()) {
                SIZE size{};
                int tx = cell.left + 4, ty = cell.top + 8;
                if (GetTextExtentPoint32W(dc, physical_label.c_str(),
                                          static_cast<int>(physical_label.size()),
                                          &size)) {
                    tx = cell.left +
                         (cell.right - cell.left - size.cx) / 2;
                    ty = cell.top +
                         (cell.bottom - cell.top - size.cy) / 2;
                }
                SetTextColor(dc, accent_);
                draw_text_runs(dc, tx < cell.left ? cell.left : tx,
                               ty < cell.top ? cell.top : ty,
                               physical_label.c_str(), physical_label.size(),
                               false);
            }
            continue;
        }

        if (!physical_label.empty()) {
            SetTextColor(dc, accent_);
            draw_text_runs(dc, cell.left + 4, cell.top + 2,
                           physical_label.c_str(), physical_label.size(),
                           false);
        }
        const SoftKeyEntry* entry =
            soft_key_at(page_, static_cast<std::size_t>(index));
        if (entry == nullptr) continue;
        const SoftKeyCase key_case = current_case();

        // R23: reference-A pages may carry a gray/upper layer. Paint it at
        // the top-right; the main layer stays large and centred below.
        const std::u32string alt_u32 = soft_key_entry_alt_label(entry, key_case);
        const std::wstring alt_label = utf32_to_wide(alt_u32.c_str());
        if (!alt_label.empty()) {
            SIZE alt_size{};
            int ax = cell.right - 4;
            if (GetTextExtentPoint32W(dc, alt_label.c_str(),
                                      static_cast<int>(alt_label.size()),
                                      &alt_size)) {
                ax -= alt_size.cx;
            }
            if (ax < cell.left + 4) ax = cell.left + 4;
            SetTextColor(dc, RGB(130, 130, 130));
            draw_text_runs(dc, ax, cell.top + 2, alt_label.c_str(),
                           alt_label.size(), false);
        }

        const std::u32string value_u32 = soft_key_entry_label(entry, key_case);
        const std::wstring main_label = utf32_to_wide(value_u32.c_str());
        if (main_label.empty()) continue;
        SIZE size{};
        int tx = cell.left + 4;
        int ty = cell.top + 15;  // R10: separated from the physical label
        if (GetTextExtentPoint32W(dc, main_label.c_str(),
                                  static_cast<int>(main_label.size()), &size)) {
            tx = cell.left + (cell.right - cell.left - size.cx) / 2;
            ty = cell.top + 13 +
                 (cell.bottom - cell.top - 13 - size.cy) / 2;
        }
        if (tx < cell.left) tx = cell.left;
        if (ty > cell.bottom - 14) ty = cell.bottom - 14;
        SetTextColor(dc, RGB(0, 0, 0));
        draw_text_runs(dc, tx, ty, main_label.c_str(), main_label.size(), true);
    }
    SelectObject(dc, old_pen);
    DeleteObject(key_pen);
    SetTextColor(dc, RGB(0, 0, 0));
}

}  // namespace ui
}  // namespace imfw
