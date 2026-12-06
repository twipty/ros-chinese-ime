// imfw — reusable IMM32 input-method framework for ReactOS
// SPDX-License-Identifier: MIT
// See LICENSE and NOTICE.txt at the repository root.
//
// See toolbar_window.h. 2026-12-01 UI-ICON-SPEC.md adjustment: the design-time
// bitmaps (product badge, ⚙, two ⌨ states) come from ui_icon_raster.hpp.
// 2026-12-06: [快]/[全] are pre-rasterised bitmaps too (photocraft text tool,
// 16/17 pt) so every icon shares the same 16x16 ink footprint. The remaining
// icons stay GDI primitives. No caption is painted in the strip.

#include "toolbar_window.h"

#include "ui_icon_raster.hpp"
#include "ui_window.h"

#include "soft_keyboard_data.hpp"

#include <windows.h>

#include <string>

namespace imfw {
namespace ui {
namespace {

constexpr int kIconBox = 18;
constexpr int kButtonPitch = 20;
constexpr int kStripPad = 4;
constexpr int kButtonCount = kToolbarIconCount;

// rose-im palette. The accent is injected by the assembled Scheme; the
// fallback is RosePinyin #B80259. Ink/idle keep the subdued Windows look.
constexpr COLORREF kDefaultAccent = RGB(0xB8, 0x02, 0x59);
constexpr COLORREF kXingmaAccent = RGB(0x7C, 0x17, 0xDF);
constexpr COLORREF kInk = RGB(56, 56, 56);
constexpr COLORREF kIdle = RGB(152, 152, 152);
constexpr COLORREF kWhite = RGB(255, 255, 255);

class PaintKit final {
public:
    explicit PaintKit(HDC dc, COLORREF accent)
        : dc_(dc),
          accent_(accent),
          rose_(CreateSolidBrush(accent)),
          ink_(CreateSolidBrush(kInk)),
          idle_(CreateSolidBrush(kIdle)),
          white_(CreateSolidBrush(kWhite)),
          rose_pen_(CreatePen(PS_SOLID, 1, accent)),
          ink_pen_(CreatePen(PS_SOLID, 1, kInk)),
          idle_pen_(CreatePen(PS_SOLID, 1, kIdle)),
          white_pen_(CreatePen(PS_SOLID, 1, kWhite)) {
        old_brush_ = SelectObject(dc_, rose_);
        old_pen_ = SelectObject(dc_, idle_pen_);
    }

    ~PaintKit() {
        SelectObject(dc_, old_brush_);
        SelectObject(dc_, old_pen_);
        DeleteObject(rose_);
        DeleteObject(ink_);
        DeleteObject(idle_);
        DeleteObject(white_);
        DeleteObject(rose_pen_);
        DeleteObject(ink_pen_);
        DeleteObject(idle_pen_);
        DeleteObject(white_pen_);
    }

    PaintKit(const PaintKit&) = delete;
    PaintKit& operator=(const PaintKit&) = delete;

    void brush(bool active) { SelectObject(dc_, active ? rose_ : white_); }
    void brush_idle() { SelectObject(dc_, idle_); }
    void pen(bool active) { SelectObject(dc_, active ? rose_pen_ : idle_pen_); }
    void pen_ink() { SelectObject(dc_, ink_pen_); }
    void pen_idle() { SelectObject(dc_, idle_pen_); }
    void pen_white() { SelectObject(dc_, white_pen_); }

    HBRUSH white_brush() const noexcept { return white_; }
    HBRUSH idle_brush() const noexcept { return idle_; }
    HBRUSH rose_brush() const noexcept { return rose_; }
    COLORREF accent() const noexcept { return accent_; }

private:
    HDC dc_;
    COLORREF accent_;
    HBRUSH rose_;
    HBRUSH ink_;
    HBRUSH idle_;
    HBRUSH white_;
    HPEN rose_pen_;
    HPEN ink_pen_;
    HPEN idle_pen_;
    HPEN white_pen_;
    HGDIOBJ old_brush_ = nullptr;
    HGDIOBJ old_pen_ = nullptr;
};

// Draw one generated 18x18 raster as run-length fills. The design PNGs are
// already alpha-composited onto white by mk_ui_icon_raster.py, so no PNG
// decoder, alpha blend or runtime font lookup happens here.
void draw_raster(HDC dc, const ui_icon_raster::Image& image, int x, int y) {
    HBRUSH brushes[256] = {};
    for (int i = 0; i < image.color_count; ++i) {
        const auto& c = image.colors[i];
        brushes[i] = CreateSolidBrush(RGB(c.r, c.g, c.b));
    }
    for (int i = 0; i < image.span_count; ++i) {
        const auto& s = image.spans[i];
        RECT r{x + s.x, y + s.y, x + s.x + s.w, y + s.y + 1};
        FillRect(dc, &r, brushes[s.c]);
    }
    for (int i = 0; i < image.color_count; ++i) DeleteObject(brushes[i]);
}

const ui_icon_raster::Image& raster_for(COLORREF accent, int which) {
    const bool xingma = accent == kXingmaAccent;
    switch (which) {
    case 0: return xingma ? ui_icon_raster::kxingmaOpenOn
                          : ui_icon_raster::kpinyinOpenOn;
    case 1: return xingma ? ui_icon_raster::kxingmaSettings
                          : ui_icon_raster::kpinyinSettings;
    case 2: return xingma ? ui_icon_raster::kxingmaKeyboardOn
                          : ui_icon_raster::kpinyinKeyboardOn;
    case 3: return xingma ? ui_icon_raster::kxingmaKeyboardOff
                          : ui_icon_raster::kpinyinKeyboardOff;
    // 2026-12-06: [快]/[全] 改取预栅格位图，与设计稿同为 16x16 墨迹。
    // 位图内已含产品主题色，故按当前 Scheme 注入的 accent 选对应产品。
    case 4: return xingma ? ui_icon_raster::kxingmaGlyphQuick
                          : ui_icon_raster::kpinyinGlyphQuick;
    default: return xingma ? ui_icon_raster::kxingmaGlyphFull
                           : ui_icon_raster::kpinyinGlyphFull;
    }
}

// [快]/[全] 由 photocraft 文字工具以 16/17 pt 预栅格化为 18x18 位图，
// 墨迹 16x16，与其他图标视觉对齐；运行时不再查字体、不画 GDI 文字。

void line(HDC dc, int x1, int y1, int x2, int y2) {
    MoveToEx(dc, x1, y1, nullptr);
    LineTo(dc, x2, y2);
}

// 中/英 + 开/关: open uses the product badge raster traced from 512 PNG;
// closed is an ink "A" (no slash, no globe). The raster is pre-composited.
void draw_open(HDC dc, PaintKit& kit, int x, int y, bool active) {
    if (active) {
        draw_raster(dc, raster_for(kit.accent(), 0), x, y);
        return;
    }
    HFONT font = CreateUiFont(14, true);
    const HGDIOBJ old_font = SelectObject(dc, font);
    const COLORREF old_color = SetTextColor(dc, kInk);
    const wchar_t glyph = L'A';
    SIZE size{};
    int tx = x + 4, ty = y + 2;
    if (GetTextExtentPoint32W(dc, &glyph, 1, &size)) {
        tx = x + (kIconBox - size.cx) / 2;
        ty = y + (kIconBox - size.cy) / 2;
    }
    TextOutW(dc, tx, ty, &glyph, 1);
    SetTextColor(dc, old_color);
    SelectObject(dc, old_font);
    DeleteObject(font);
}

// 全角/半角: full moon = fullwidth, crescent = halfwidth. Both use the accent;
// the crescent is cut out with the white cell background (default state).
void draw_width(HDC dc, PaintKit& kit, int x, int y, bool active) {
    kit.brush(true);
    kit.pen(true);
    Ellipse(dc, x + 3, y + 2, x + 15, y + 16);
    if (!active) {
        kit.brush(false);
        kit.pen_white();
        Ellipse(dc, x + 6, y + 1, x + 18, y + 13);
    }
}

// 中/英标点 (R11, rose-im-brand/ui-icons): Chinese state = hollow 「。」 ring
// plus a themed 「，」 droplet; English state = grey comma plus a solid period.
// Independent of the Width moon: widening ASCII never rewrites a punctuation
// glyph, and this button never touches character width.
void draw_punctuation(HDC dc, PaintKit& kit, int x, int y, bool active) {
    if (active) {
        kit.brush(true);
        kit.pen(true);
        Ellipse(dc, x + 2, y + 8, x + 8, y + 14);       // Chinese period ring
        Ellipse(dc, x + 11, y + 2, x + 15, y + 6);      // comma head
        line(dc, x + 13, y + 5, x + 10, y + 11);        // comma tail
        line(dc, x + 13, y + 5, x + 15, y + 9);
        kit.brush(false);                               // hollow the ring
        kit.pen_white();
        Ellipse(dc, x + 3, y + 9, x + 7, y + 13);
        return;
    }
    kit.brush_idle();
    kit.pen_idle();
    Ellipse(dc, x + 3, y + 4, x + 6, y + 7);            // scaled-down comma
    line(dc, x + 5, y + 6, x + 3, y + 10);
    line(dc, x + 5, y + 6, x + 7, y + 8);
    Ellipse(dc, x + 10, y + 10, x + 14, y + 14);        // English period
}

// [快]/[全]: pre-rasterised bitmaps; active=false is 快, true is 全.
void draw_glyph(HDC dc, PaintKit& kit, int x, int y, bool active) {
    draw_raster(dc, raster_for(kit.accent(), active ? 5 : 4), x, y);
}

// 整句输入: three lines; the last is short in BOTH states. Only the colour
// changes (2026-12-01 spec §2), so length cannot be mistaken for a state.
void draw_sentence(HDC dc, PaintKit& kit, int x, int y, bool active) {
    kit.pen(active);
    line(dc, x + 4, y + 4, x + 14, y + 4);
    line(dc, x + 4, y + 8, x + 14, y + 8);
    line(dc, x + 4, y + 12, x + 10, y + 12);
}

// 设置: design-time ⚙ bitmap, always in the accent colour.
void draw_settings(HDC dc, PaintKit& kit, int x, int y) {
    draw_raster(dc, raster_for(kit.accent(), 1), x, y);
}

// 软键盘: design-time ⌨ bitmap; pressed state is the inverted raster.
void draw_keyboard(HDC dc, PaintKit& kit, int x, int y, bool active) {
    draw_raster(dc, raster_for(kit.accent(), active ? 2 : 3), x, y);
}

}  // namespace

void ToolbarWindow::set_state(const ToolbarState& state) {
    bool changed = false;
    for (int i = 0; i < kButtonCount; ++i) {
        const bool next = state.icon_active(i);
        if (active_[i] != next) {
            active_[i] = next;
            changed = true;
        }
    }
    // A capability removes the button; it does not merely grey it out. The
    // strip is re-laid out on the next measure, leaving no empty slot.
    const int sentence = static_cast<int>(ToolbarIcon::Sentence);
    if (shown_[sentence] != state.sentence_available) {
        shown_[sentence] = state.sentence_available;
        changed = true;
    }
    // ToolbarState carries 0x00RRGGBB; COLORREF is 0x00BBGGRR.
    const std::uint32_t rgb = state.accent_rgb;
    const COLORREF accent = RGB((rgb >> 16) & 0xFF, (rgb >> 8) & 0xFF, rgb & 0xFF);
    if (accent_ != accent) {
        accent_ = accent;
        changed = true;
    }
    if (changed && hwnd_ != nullptr) {
        InvalidateRect(hwnd_, nullptr, TRUE);
        note_invalidate();
    }
}

int ToolbarWindow::button_x() const { return kStripPad; }

int ToolbarWindow::visible_count() const noexcept {
    int n = 0;
    for (int i = 0; i < kButtonCount; ++i) {
        if (shown_[i]) ++n;
    }
    return n;
}

int ToolbarWindow::icon_at(int slot) const {
    if (slot < 0) return -1;
    for (int i = 0; i < kButtonCount; ++i) {
        if (!shown_[i]) continue;
        if (slot == 0) return i;
        --slot;
    }
    return -1;
}

int ToolbarWindow::measure_width() const {
    return 2 * kStripPad + visible_count() * kButtonPitch;
}

bool ToolbarWindow::hit_button(int x, int y, int* index) const {
    const int bx = button_x();
    if (y < 0 || y > kIconBox + 4) return false;
    const int rel = x - bx;
    const int count = visible_count();
    for (int slot = 0; slot < count; ++slot) {
        const int start = slot * kButtonPitch;
        if (rel < start || rel >= start + kIconBox) continue;
        const int icon = icon_at(slot);
        if (icon < 0) return false;
        if (index != nullptr) *index = icon;
        return true;
    }
    return false;
}

void ToolbarWindow::dispatch(ToolbarAction action) {
    if (handler_ != nullptr) handler_(action, context_);
}

void ToolbarWindow::show_context_menu(int x, int y, int button_index) {
    HMENU menu = CreatePopupMenu();
    if (menu == nullptr) {
        dispatch(ToolbarAction::OpenSettings);
        return;
    }
    // R15: Windows/Sogou language bars open a category list on a RIGHT click
    // of the keyboard icon. Keep the legacy strip menu for every other button
    // and for the background, so no existing shortcut is lost.
    if (button_index == static_cast<int>(ToolbarIcon::Keyboard) &&
        page_handler_ != nullptr) {
        constexpr UINT kPageCommandBase = 100;
        for (int i = 0; i < kSoftKeyPageCount; ++i) {
            const wchar_t* label = soft_key_tab_label(i);
            AppendMenuW(menu, MF_STRING, kPageCommandBase + i,
                        label != nullptr ? label : L"");
        }
        POINT pt{x, y};
        ClientToScreen(hwnd_, &pt);
        const UINT cmd = TrackPopupMenu(menu, TPM_RETURNCMD, pt.x, pt.y, 0,
                                        hwnd_, nullptr);
        DestroyMenu(menu);
        if (cmd >= kPageCommandBase &&
            cmd < kPageCommandBase + kSoftKeyPageCount) {
            page_handler_(static_cast<int>(cmd - kPageCommandBase),
                          page_context_);
        }
        return;
    }
    AppendMenuW(menu, MF_STRING, 1, L"设置...");
    AppendMenuW(menu, MF_STRING, 2, L"软键盘");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, 3, L"中/英");
    AppendMenuW(menu, MF_STRING, 4, L"全/半角");
    AppendMenuW(menu, MF_STRING, 7, L"中/英标点");
    AppendMenuW(menu, MF_STRING, 5, L"[快]/[全]");
    if (shown_[static_cast<int>(ToolbarIcon::Sentence)]) {
        AppendMenuW(menu, MF_STRING, 6, L"整句输入");
    }

    POINT pt{x, y};
    ClientToScreen(hwnd_, &pt);
    const UINT cmd = TrackPopupMenu(menu, TPM_RETURNCMD, pt.x, pt.y, 0,
                                    hwnd_, nullptr);
    DestroyMenu(menu);

    switch (cmd) {
    case 1: dispatch(ToolbarAction::OpenSettings); break;
    case 2: dispatch(ToolbarAction::ToggleKeyboard); break;
    case 3: dispatch(ToolbarAction::ToggleOpen); break;
    case 4: dispatch(ToolbarAction::ToggleWidth); break;
    case 7: dispatch(ToolbarAction::TogglePunctuation); break;
    case 5: dispatch(ToolbarAction::ToggleGlyph); break;
    case 6: dispatch(ToolbarAction::ToggleSentence); break;
    default: break;
    }
}

void ToolbarWindow::on_paint(HDC dc, const RECT& client) {
    FillRect(dc, &client,
             reinterpret_cast<HBRUSH>(GetStockObject(LTGRAY_BRUSH)));
    SetBkMode(dc, TRANSPARENT);

    PaintKit kit(dc, accent_);
    const int bx = button_x();
    const int count = visible_count();
    for (int slot = 0; slot < count; ++slot) {
        const int i = icon_at(slot);
        if (i < 0) continue;
        const int x = bx + slot * kButtonPitch + 1;
        const int y = 2;
        RECT cell{x, y, x + kIconBox, y + kIconBox};
        FillRect(dc, &cell, kit.white_brush());
        switch (i) {
        case static_cast<int>(ToolbarIcon::Open):
            draw_open(dc, kit, x, y, active_[i]);
            break;
        case static_cast<int>(ToolbarIcon::Width):
            draw_width(dc, kit, x, y, active_[i]);
            break;
        case static_cast<int>(ToolbarIcon::Punctuation):
            draw_punctuation(dc, kit, x, y, active_[i]);
            break;
        case static_cast<int>(ToolbarIcon::Glyph):
            draw_glyph(dc, kit, x, y, active_[i]);
            break;
        case static_cast<int>(ToolbarIcon::Sentence):
            draw_sentence(dc, kit, x, y, active_[i]);
            break;
        case static_cast<int>(ToolbarIcon::Settings):
            draw_settings(dc, kit, x, y);
            break;
        case static_cast<int>(ToolbarIcon::Keyboard):
            draw_keyboard(dc, kit, x, y, active_[i]);
            break;
        default:
            break;
        }
    }
}

void ToolbarWindow::on_user_move() {
    // Pin the position: dock_bottom_right() will no longer override it.
    user_positioned_ = true;
}

void ToolbarWindow::on_click(int x, int y, bool right_button) {
    int index = -1;
    const bool on_button = hit_button(x, y, &index);
    if (right_button) {
        show_context_menu(x, y, on_button ? index : -1);
        return;
    }
    if (on_button) {
        switch (index) {
        case static_cast<int>(ToolbarIcon::Open):
            dispatch(ToolbarAction::ToggleOpen); break;
        case static_cast<int>(ToolbarIcon::Width):
            dispatch(ToolbarAction::ToggleWidth); break;
        case static_cast<int>(ToolbarIcon::Punctuation):
            dispatch(ToolbarAction::TogglePunctuation); break;
        case static_cast<int>(ToolbarIcon::Glyph):
            dispatch(ToolbarAction::ToggleGlyph); break;
        case static_cast<int>(ToolbarIcon::Sentence):
            dispatch(ToolbarAction::ToggleSentence); break;
        case static_cast<int>(ToolbarIcon::Settings):
            dispatch(ToolbarAction::OpenSettings); break;
        case static_cast<int>(ToolbarIcon::Keyboard):
            dispatch(ToolbarAction::ToggleKeyboard); break;
        default: break;
        }
        return;
    }
    // The strip background is a generous fallback target for the primary
    // action, the same way Windows' language bar strips behave.
    dispatch(ToolbarAction::ToggleOpen);
}

}  // namespace ui
}  // namespace imfw
