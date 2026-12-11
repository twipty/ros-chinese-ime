// RosPinyin - Simplified Chinese pinyin IME for ReactOS
// SPDX-License-Identifier: MIT
//
// See ui_window.h. All window classes are registered on first use (the IME
// entry points), never from DllMain.

#include "ui_window.h"

#include <imfw/glyph_plane.hpp>

#include <windows.h>

#include <cwchar>
#include <set>
#include <string>     // std::u16string lives here (MinGW has no <u16string> header)
#include <vector>

namespace imfw {
namespace ui {
namespace {

// RoseSymbol is a merged, subsetted font that covers every glyph on every
// soft-keyboard page (Latin/Greek/Cyrillic, IPA, CJK, kana, Hangul, Hebrew,
// Runic, arrows, box drawing, cards, mahjong and musical symbols). It is
// installed by the owner-side M6 package; keep the older faces as fallbacks.
const wchar_t* const kFontFaces[] = {
    L"RoseSymbol",
    L"Droid Sans Fallback",
    L"Noto Sans SC",
    L"Microsoft YaHei",
    L"SimSun",
    L"Arial Unicode MS",
};

// L1 font fallback: UI labels (soft-keyboard captions, settings dialog text)
// are Chinese and are NOT covered by RoseSymbol, which only subsets the symbol
// page glyphs. This list puts a real CJK face first; RoseSymbol stays the LAST
// resort so an untranslated label is still paintable on a bare ReactOS box.
const wchar_t* const kUiFontFaces[] = {
    L"Droid Sans Fallback",
    L"Noto Sans SC",
    L"Microsoft YaHei",
    L"SimSun",
    L"Arial Unicode MS",
    L"RoseSymbol",
};

bool ascii_iequal(const wchar_t* a, const wchar_t* b) {
    while (*a != L'\0' && *b != L'\0') {
        wchar_t ca = *a;
        wchar_t cb = *b;
        if (ca >= L'A' && ca <= L'Z') ca = static_cast<wchar_t>(ca - L'A' + L'a');
        if (cb >= L'A' && cb <= L'Z') cb = static_cast<wchar_t>(cb - L'A' + L'a');
        if (ca != cb) return false;
        ++a;
        ++b;
    }
    return *a == L'\0' && *b == L'\0';
}

// On Win32 wchar_t is 16-bit, so a wstring is already a UTF-16 unit sequence.
// Copy to char16_t for the Windows-free split_into_runs() (char16_t is 16-bit
// on every platform, which is what lets the host test pin the exact runs).
std::u16string as_utf16(const wchar_t* text, std::size_t len) {
    std::u16string out;
    out.reserve(len);
    for (std::size_t i = 0; i < len; ++i) {
        out.push_back(static_cast<char16_t>(text[i]));
    }
    return out;
}

// Per-process window-class registry. CRITICAL_SECTION instead of std::mutex
// keeps libwinpthread out of the IME PE (see session_store.cpp); a set keyed
// by class name lets two assembled IME DLLs (distinct Scheme class names)
// coexist in one process.
class WindowRegistry {
public:
    WindowRegistry() { InitializeCriticalSection(&cs_); }
    ~WindowRegistry() { DeleteCriticalSection(&cs_); }

    bool register_once(HINSTANCE inst, const wchar_t* class_name) {
        EnterCriticalSection(&cs_);
        bool result = true;
        if (seen_.insert(std::wstring(class_name)).second) {
            WNDCLASSEXW wc{};
            wc.cbSize = sizeof(wc);
            wc.style = 0;
            wc.lpfnWndProc = &UiWindow::wnd_proc;
            wc.hInstance = inst;
            wc.hbrBackground = nullptr;
            wc.lpszMenuName = nullptr;
            wc.lpszClassName = class_name;
            result = RegisterClassExW(&wc) != 0;
        }
        LeaveCriticalSection(&cs_);
        return result;
    }

private:
    CRITICAL_SECTION cs_;
    std::set<std::wstring> seen_;
};

// A0-6 (X3-b): the mutable per-process UI state lives in one context object
// instead of two unrelated globals. Win32 still uses a single default
// instance (an IME DLL is loaded once per process), so behaviour is unchanged;
// a second frontend that hosts several sessions in one process can own one
// UiRuntime per session instead of sharing these counters/registrations.
struct UiRuntime {
    WindowRegistry registry;  // constructed on first use, never in DllMain
    UiStats stats;
};

UiRuntime& ui_runtime() {
    static UiRuntime instance;
    return instance;
}

}  // namespace

UiStats ui_stats() { return ui_runtime().stats; }

void note_invalidate() { ++ui_runtime().stats.invalidates; }

HFONT CreateFontIfResolved(const wchar_t* face, int pixel_height, int weight) {
    if (face == nullptr || face[0] == L'\0') return nullptr;
    HFONT font = CreateFontW(pixel_height, 0, 0, 0, weight, FALSE, FALSE,
                             FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                             CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY,
                             DEFAULT_PITCH | FF_DONTCARE, face);
    if (font == nullptr) return nullptr;

    HDC dc = GetDC(nullptr);
    HGDIOBJ old = SelectObject(dc, font);
    wchar_t actual[LF_FACESIZE] = {};
    GetTextFaceW(dc, LF_FACESIZE, actual);
    SelectObject(dc, old);
    ReleaseDC(nullptr, dc);

    if (ascii_iequal(actual, face)) return font;
    DeleteObject(font);
    return nullptr;
}

HFONT CreateUiFont(int pixel_height, bool bold) {
    const int weight = bold ? 700 : FW_NORMAL;
    for (const wchar_t* face : kFontFaces) {
        HFONT font = CreateFontIfResolved(face, pixel_height, weight);
        if (font != nullptr) return font;
    }
    // Last resort: let GDI pick any font. At least Latin pinyin stays visible
    // on a bare ReactOS installation without a CJK font registry entry.
    return CreateFontW(pixel_height, 0, 0, 0, weight, FALSE, FALSE, FALSE,
                       DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                       DEFAULT_QUALITY, DEFAULT_PITCH | FF_DONTCARE, nullptr);
}

HFONT CreateUiTextFont(int pixel_height) {
    for (const wchar_t* face : kUiFontFaces) {
        HFONT font = CreateFontIfResolved(face, pixel_height, FW_NORMAL);
        if (font != nullptr) return font;
    }
    return nullptr;
}

// M6: probe the bundled symbol font once per process. kFontFaces[0] is
// RoseSymbol, so an unresolved first candidate means GDI substituted a face
// that has no Runic / musical / card glyphs. The installer ships this font;
// reaching here means registration failed or the package was installed by a
// pre-M6 build. Cached because the probe costs a CreateFont + GetDC, and a
// newly installed font only becomes visible after a reboot anyway.
bool RoseSymbolFontAvailable() {
    static const bool available = [] {
        HFONT font = CreateFontIfResolved(kFontFaces[0], 16, FW_NORMAL);
        if (font == nullptr) return false;
        DeleteObject(font);
        return true;
    }();
    return available;
}

// M6: one font factory for both initial creation and a settings-driven
// resize. Never called from DllMain; the window must already exist.
// A plane font is cached ONLY when GDI really resolved that face. Missing
// WenJin planes therefore fall back to the baseline RoseSymbol font, which
// covers every soft-keyboard glyph instead of rendering tofu/blank keys.
void create_window_fonts(HFONT& base, HFONT& ui_text, HFONT planes[4],
                         int pixel_height) {
    base = CreateUiFont(pixel_height);
    ui_text = CreateUiTextFont(pixel_height);
    if (ui_text == nullptr) ui_text = base;  // never leave a null HFONT
    for (imfw::WenJinPlane plane : {imfw::WenJinPlane::Plane0,
                                    imfw::WenJinPlane::Plane2,
                                    imfw::WenJinPlane::Plane3}) {
        const wchar_t* face = imfw::plane_face_name(plane);
        if (face == nullptr) continue;
        HFONT font = CreateFontIfResolved(face, pixel_height, FW_NORMAL);
        if (font == nullptr) continue;
        planes[static_cast<int>(plane)] = font;
    }
}

bool RegisterUiWindowClass(HINSTANCE inst, const wchar_t* class_name) {
    if (inst == nullptr || class_name == nullptr || class_name[0] == L'\0') {
        return false;
    }
    return ui_runtime().registry.register_once(inst, class_name);
}

UiWindow::~UiWindow() {
    if (hwnd_ != nullptr) {
        DestroyWindow(hwnd_);
        hwnd_ = nullptr;
    }
    // ui_text may alias base (fallback); compare BEFORE either is deleted.
    const bool ui_aliases_base = (ui_font_ == font_);
    if (font_ != nullptr) {
        DeleteObject(font_);
        font_ = nullptr;
    }
    if (ui_font_ != nullptr && !ui_aliases_base) {
        DeleteObject(ui_font_);
        ui_font_ = nullptr;
    }
    for (HFONT& plane_font : plane_fonts_) {
        if (plane_font != nullptr) {
            DeleteObject(plane_font);
            plane_font = nullptr;
        }
    }
}

bool UiWindow::ensure_created(HINSTANCE inst, const wchar_t* class_name,
                              const wchar_t* window_name, int width,
                              int height, DWORD style, DWORD ex_style) {
    if (hwnd_ != nullptr) return true;
    RegisterUiWindowClass(inst, class_name);

    width_ = width;
    height_ = height;
    hwnd_ = CreateWindowExW(ex_style, class_name, window_name, style, 0, 0,
                            width, height, nullptr, nullptr, inst, nullptr);
    if (hwnd_ == nullptr) return false;

    SetWindowLongPtrW(hwnd_, GWLP_USERDATA,
                      reinterpret_cast<LONG_PTR>(this));
    // P1 [全] mode caches one HFONT per WenJin plane at creation time, never
    // in WM_PAINT. CreateFontW on a missing face returns a usable handle that
    // GDI silently substitutes, so we now verify the face and leave the slot
    // null (baseline RoseSymbol) when it is unavailable. M6: the height comes
    // from Settings::ui_font_size.
    create_window_fonts(font_, ui_font_, plane_fonts_, font_pixel_height_);
    return true;
}

void UiWindow::set_font_pixel_height(int height) {
    if (height <= 0 || height == font_pixel_height_) return;
    font_pixel_height_ = height;
    if (hwnd_ == nullptr) return;  // ensure_created() will use the new height

    const bool ui_aliases_base = (ui_font_ == font_);
    if (font_ != nullptr) DeleteObject(font_);
    font_ = nullptr;
    if (ui_font_ != nullptr && !ui_aliases_base) DeleteObject(ui_font_);
    ui_font_ = nullptr;
    for (HFONT& plane_font : plane_fonts_) {
        if (plane_font != nullptr) DeleteObject(plane_font);
        plane_font = nullptr;
    }
    create_window_fonts(font_, ui_font_, plane_fonts_, height);
}

// Returns the cached font for a plane run. None -> baseline font_ (the
// numbering / Latin / punctuation path), which keeps [快] and the pure-ASCII
// parts of [全] byte-for-byte identical to the old single-font rendering.
HFONT UiWindow::font_for_plane(imfw::WenJinPlane plane) const {
    if (plane == imfw::WenJinPlane::None) return font_;
    const int idx = static_cast<int>(plane);
    if (idx > 0 && idx < 4 && plane_fonts_[idx] != nullptr) {
        return plane_fonts_[idx];
    }
    return font_;  // defensive: never hand a null HFONT to SelectObject
}

int UiWindow::draw_text_runs(HDC dc, int x, int y, const wchar_t* text,
                             std::size_t len, bool full_glyph) {
    if (!full_glyph || text == nullptr || len == 0) {
        // Old path, unchanged: one font, one TextOutW, one measurement.
        const HGDIOBJ old = font_ != nullptr ? SelectObject(dc, font_) : nullptr;
        if (text != nullptr && len != 0) {
            TextOutW(dc, x, y, text, static_cast<int>(len));
        }
        SIZE size{};
        int width = 0;
        if (text != nullptr && len != 0 &&
            GetTextExtentPoint32W(dc, text, static_cast<int>(len), &size)) {
            width = size.cx;
        }
        if (old != nullptr) SelectObject(dc, old);
        return width;
    }

    const std::u16string utf16 = as_utf16(text, len);
    const std::vector<imfw::GlyphRun> runs = imfw::split_into_runs(utf16);
    int advance = 0;
    for (const auto& run : runs) {
        HFONT font = font_for_plane(run.plane);
        const HGDIOBJ old = font != nullptr ? SelectObject(dc, font) : nullptr;
        const wchar_t* piece = text + run.offset;
        const int n = static_cast<int>(run.length);
        TextOutW(dc, x + advance, y, piece, n);
        SIZE size{};
        if (GetTextExtentPoint32W(dc, piece, n, &size)) advance += size.cx;
        if (old != nullptr) SelectObject(dc, old);
    }
    return advance;
}

int UiWindow::draw_ui_text(HDC dc, int x, int y, const wchar_t* text,
                           std::size_t len) {
    if (text == nullptr || len == 0) return 0;
    const HGDIOBJ old = ui_font_ != nullptr ? SelectObject(dc, ui_font_)
                                            : nullptr;
    TextOutW(dc, x, y, text, static_cast<int>(len));
    SIZE size{};
    int width = 0;
    if (GetTextExtentPoint32W(dc, text, static_cast<int>(len), &size)) {
        width = size.cx;
    }
    if (old != nullptr) SelectObject(dc, old);
    return width;
}

int UiWindow::measure_ui_text(HDC dc, const wchar_t* text, std::size_t len) {
    if (text == nullptr || len == 0) return 0;
    const HGDIOBJ old = ui_font_ != nullptr ? SelectObject(dc, ui_font_)
                                            : nullptr;
    SIZE size{};
    int width = 0;
    if (GetTextExtentPoint32W(dc, text, static_cast<int>(len), &size)) {
        width = size.cx;
    }
    if (old != nullptr) SelectObject(dc, old);
    return width;
}

int UiWindow::measure_text_runs(HDC dc, const wchar_t* text, std::size_t len,
                                bool full_glyph) {
    if (!full_glyph || text == nullptr || len == 0) {
        const HGDIOBJ old = font_ != nullptr ? SelectObject(dc, font_) : nullptr;
        SIZE size{};
        int width = 0;
        if (text != nullptr && len != 0 &&
            GetTextExtentPoint32W(dc, text, static_cast<int>(len), &size)) {
            width = size.cx;
        }
        if (old != nullptr) SelectObject(dc, old);
        return width;
    }

    const std::u16string utf16 = as_utf16(text, len);
    const std::vector<imfw::GlyphRun> runs = imfw::split_into_runs(utf16);
    int advance = 0;
    for (const auto& run : runs) {
        HFONT font = font_for_plane(run.plane);
        const HGDIOBJ old = font != nullptr ? SelectObject(dc, font) : nullptr;
        SIZE size{};
        if (GetTextExtentPoint32W(dc, text + run.offset,
                                  static_cast<int>(run.length), &size)) {
            advance += size.cx;
        }
        if (old != nullptr) SelectObject(dc, old);
    }
    return advance;
}

void UiWindow::show() {
    if (hwnd_ == nullptr) return;
    // ShowWindow on an already-visible window still sends WM_SHOWWINDOW in
    // some implementations and always forces a z-order pass; with one call per
    // engine update that is a visible flicker. Only do it when hidden.
    if (!visible_) {
        ShowWindow(hwnd_, SW_SHOWNOACTIVATE);
        visible_ = true;
        ++ui_runtime().stats.show_real;
    }
}

void UiWindow::hide() {
    if (hwnd_ == nullptr) return;
    if (visible_) {
        ShowWindow(hwnd_, SW_HIDE);
        visible_ = false;
    }
}

void UiWindow::move_to(int x, int y) {
    apply_geometry(x, y, width_, height_);
}

void UiWindow::apply_geometry(int x, int y, int width, int height) {
    if (hwnd_ == nullptr) return;
    ++ui_runtime().stats.place_calls;

    // P0-3: the composition window used to grow its cached width_/height_ but
    // never tell Win32, so "zhongguo" was clipped to the width measured for
    // "zhong". Sizing belongs here, together with the position, and both are
    // skipped when unchanged so a caret that did not move costs no messages.
    if (width <= 0) width = width_;
    if (height <= 0) height = height_;
    if (x == applied_x_ && y == applied_y_ && width == applied_w_ &&
        height == applied_h_) {
        return;
    }

    SetWindowPos(hwnd_, HWND_TOPMOST, x, y, width, height,
                 SWP_NOZORDER | SWP_NOACTIVATE);
    applied_x_ = x;
    applied_y_ = y;
    applied_w_ = width;
    applied_h_ = height;
    width_ = width;
    height_ = height;
    ++ui_runtime().stats.place_changes;
}

UiWindow* UiWindow::from_handle(HWND hwnd) {
    if (hwnd == nullptr) return nullptr;
    return reinterpret_cast<UiWindow*>(
        static_cast<std::uintptr_t>(GetWindowLongPtrW(hwnd, GWLP_USERDATA)));
}

LRESULT CALLBACK UiWindow::wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    UiWindow* self = from_handle(hwnd);
    switch (msg) {
    case WM_CREATE:
        return 0;
    case WM_ERASEBKGND:
        return 1;  // on_paint fills the whole client area
    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;
    case WM_NCHITTEST: {
        // S2 R2: a draggable popup (the toolbar) claims HTCAPTION on its
        // background so the system moves it with the standard caption gesture.
        // Buttons still return HTCLIENT and keep their click behaviour.
        if (self != nullptr) {
            POINT pt{static_cast<short>(LOWORD(lp)),
                     static_cast<short>(HIWORD(lp))};
            ScreenToClient(hwnd, &pt);
            int hit = 0;  // HTCLIENT
            if (self->on_hit_test(pt.x, pt.y, &hit)) return hit;
        }
        // R13: a real caption must keep the system's HTCAPTION/HTCLOSE etc.
        // Forcing HTCLIENT here made the native close button unclickable.
        return DefWindowProcW(hwnd, msg, wp, lp);
    }
    case WM_CLOSE:
        // R13: the caption's X sends WM_CLOSE, not a client click. Hide the
        // persistent popup instead of destroying it, and let its owner refresh
        // the toolbar button state through the visibility callback.
        if (self != nullptr) {
            self->on_close();
            return 0;
        }
        return DefWindowProcW(hwnd, msg, wp, lp);
    case WM_EXITSIZEMOVE:
        // Fires only after an interactive drag/resize, never for SetWindowPos.
        if (self != nullptr) self->on_user_move();
        return 0;
    case WM_TIMER:
        // R9: the soft keyboard polls physical key state on a short timer.
        if (self != nullptr) self->on_timer(static_cast<int>(wp));
        return 0;
    case WM_LBUTTONDOWN: {
        const int x = static_cast<short>(LOWORD(lp));
        const int y = static_cast<short>(HIWORD(lp));
        if (self == nullptr) return 0;
        if (self->draggable_by_client()) {
            // 2026-12-02 (owner: "拖动不跟手 / 闪烁 / 位置漂移"): hand the
            // move to the OS. WM_NCLBUTTONDOWN with HTCAPTION enters the
            // system's modal caption-drag loop; the window follows the cursor
            // in SCREEN coordinates with no per-message SetWindowPos, so it
            // cannot drift or flicker. Screen points are compared before and
            // after the loop: a short press is still a button click, and the
            // CLIENT point captured BEFORE the move is used for that click
            // (after a drag the client origin has shifted).
            POINT down{};
            GetCursorPos(&down);
            const LPARAM screen_lp =
                static_cast<LPARAM>(static_cast<DWORD>(down.x) |
                                    (static_cast<DWORD>(down.y) << 16));
            SendMessageW(hwnd, WM_NCLBUTTONDOWN,
                         static_cast<WPARAM>(HTCAPTION), screen_lp);
            POINT up{};
            GetCursorPos(&up);
            constexpr int kClickSlop = 4;
            if (up.x - down.x >= -kClickSlop && up.x - down.x <= kClickSlop &&
                up.y - down.y >= -kClickSlop && up.y - down.y <= kClickSlop) {
                self->on_click(x, y, false);
            }
        } else {
            self->on_click(x, y, false);
        }
        return 0;
    }
    case WM_RBUTTONDOWN: {
        const int x = static_cast<short>(LOWORD(lp));
        const int y = static_cast<short>(HIWORD(lp));
        if (self != nullptr) self->on_click(x, y, true);
        return 0;
    }
    case WM_PAINT: {
        if (self == nullptr) {
            PAINTSTRUCT ps{};
            HDC dc = BeginPaint(hwnd, &ps);
            EndPaint(hwnd, &ps);
            return 0;
        }
        PAINTSTRUCT ps{};
        HDC dc = BeginPaint(hwnd, &ps);
        RECT client{};
        GetClientRect(hwnd, &client);
        self->on_paint(dc, client);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_DESTROY:
        if (self != nullptr) self->hwnd_ = nullptr;
        return 0;
    default:
        return DefWindowProcW(hwnd, msg, wp, lp);
    }
}

}  // namespace ui
}  // namespace imfw
