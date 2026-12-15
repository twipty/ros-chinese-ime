// imfw — reusable IMM32 input-method framework for ReactOS
// SPDX-License-Identifier: MIT
// See LICENSE and NOTICE.txt at the repository root.
//
// See toolbar_window.h. 2026-12-15 ArtCraft vector redraw: all seven toolbar
// icons (13 states, 26 bitmaps across two products) are exported from the
// VectorCraft masters at docs/icos/ui-icons/artcraft, compiled into
// ui_icon_raster.hpp by tools/mk_ui_icon_raster.py, and blitted as spans.
// No PNG decoder, no runtime GDI font and no geometric primitives remain in
// this painter; the accent colour is baked into each product's raster and the
// live Scheme accent selects the product set.

#include "toolbar_window.h"

#include "ui_icon_raster.hpp"

#include "soft_keyboard_data.hpp"

#include <windows.h>

namespace imfw {
namespace ui {
namespace {

constexpr int kIconBox = 18;
constexpr int kButtonPitch = 20;
constexpr int kStripPad = 4;
constexpr int kButtonCount = kToolbarIconCount;

// RoseXingma accent. Pinyin is the fallback for every other accent value.
constexpr COLORREF kXingmaAccent = RGB(0x7C, 0x17, 0xDF);
constexpr COLORREF kWhite = RGB(255, 255, 255);

// Raster slots: the 13 designed states shared by both products.
enum RasterSlot : int {
    kOpenOn = 0,
    kOpenOff,
    kWidthHalf,
    kWidthFull,
    kPunctuationZh,
    kPunctuationEn,
    kGlyphQuick,
    kGlyphFull,
    kSentenceOn,
    kSentenceOff,
    kSettings,
    kKeyboardOn,
    kKeyboardOff,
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
    case kOpenOn:
        return xingma ? ui_icon_raster::kxingmaOpenOn
                      : ui_icon_raster::kpinyinOpenOn;
    case kOpenOff:
        return xingma ? ui_icon_raster::kxingmaOpenOff
                      : ui_icon_raster::kpinyinOpenOff;
    case kWidthHalf:
        return xingma ? ui_icon_raster::kxingmaWidthHalf
                      : ui_icon_raster::kpinyinWidthHalf;
    case kWidthFull:
        return xingma ? ui_icon_raster::kxingmaWidthFull
                      : ui_icon_raster::kpinyinWidthFull;
    case kPunctuationZh:
        return xingma ? ui_icon_raster::kxingmaPunctuationZh
                      : ui_icon_raster::kpinyinPunctuationZh;
    case kPunctuationEn:
        return xingma ? ui_icon_raster::kxingmaPunctuationEn
                      : ui_icon_raster::kpinyinPunctuationEn;
    case kGlyphQuick:
        return xingma ? ui_icon_raster::kxingmaGlyphQuick
                      : ui_icon_raster::kpinyinGlyphQuick;
    case kGlyphFull:
        return xingma ? ui_icon_raster::kxingmaGlyphFull
                      : ui_icon_raster::kpinyinGlyphFull;
    case kSentenceOn:
        return xingma ? ui_icon_raster::kxingmaSentenceOn
                      : ui_icon_raster::kpinyinSentenceOn;
    case kSentenceOff:
        return xingma ? ui_icon_raster::kxingmaSentenceOff
                      : ui_icon_raster::kpinyinSentenceOff;
    case kSettings:
        return xingma ? ui_icon_raster::kxingmaSettings
                      : ui_icon_raster::kpinyinSettings;
    case kKeyboardOn:
        return xingma ? ui_icon_raster::kxingmaKeyboardOn
                      : ui_icon_raster::kpinyinKeyboardOn;
    default:  // kKeyboardOff
        return xingma ? ui_icon_raster::kxingmaKeyboardOff
                      : ui_icon_raster::kpinyinKeyboardOff;
    }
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

    const HBRUSH white = CreateSolidBrush(kWhite);
    const int bx = button_x();
    const int count = visible_count();
    for (int slot = 0; slot < count; ++slot) {
        const int i = icon_at(slot);
        if (i < 0) continue;
        const int x = bx + slot * kButtonPitch + 1;
        const int y = 2;
        RECT cell{x, y, x + kIconBox, y + kIconBox};
        FillRect(dc, &cell, white);
        switch (i) {
        case static_cast<int>(ToolbarIcon::Open):
            draw_raster(dc, raster_for(accent_, active_[i] ? kOpenOn : kOpenOff), x, y);
            break;
        case static_cast<int>(ToolbarIcon::Width):
            draw_raster(dc, raster_for(accent_, active_[i] ? kWidthFull : kWidthHalf), x, y);
            break;
        case static_cast<int>(ToolbarIcon::Punctuation):
            draw_raster(dc, raster_for(accent_, active_[i] ? kPunctuationZh : kPunctuationEn), x, y);
            break;
        case static_cast<int>(ToolbarIcon::Glyph):
            draw_raster(dc, raster_for(accent_, active_[i] ? kGlyphFull : kGlyphQuick), x, y);
            break;
        case static_cast<int>(ToolbarIcon::Sentence):
            draw_raster(dc, raster_for(accent_, active_[i] ? kSentenceOn : kSentenceOff), x, y);
            break;
        case static_cast<int>(ToolbarIcon::Settings):
            draw_raster(dc, raster_for(accent_, kSettings), x, y);
            break;
        case static_cast<int>(ToolbarIcon::Keyboard):
            draw_raster(dc, raster_for(accent_, active_[i] ? kKeyboardOn : kKeyboardOff), x, y);
            break;
        default:
            break;
        }
    }
    DeleteObject(white);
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
