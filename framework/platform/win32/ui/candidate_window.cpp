// RosPinyin - Simplified Chinese pinyin IME for ReactOS
// SPDX-License-Identifier: MIT
//
// See candidate_window.h. M6 adds three settings-driven presentation details:
// rows per page (horizontal = one row, vertical = one candidate per row),
// font pixel height and text colour. Every one falls back to the pre-M6
// rendering when it holds its default value.

#include "candidate_window.h"

#include <windows.h>

#include <cstddef>
#include <string>
#include <vector>

namespace imfw {
namespace ui {
namespace {

std::wstring utf32_to_wide(const std::u32string& text) {
    std::wstring out;
    out.reserve(text.size());
    for (const char32_t cp : text) {
        if (cp == 0) break;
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

// UTF-8 reading annotation from U-mode (e.g. "míng" / "ming2"). Minimal
// decoder: valid UTF-8 bytes -> UTF-16 code units; invalid bytes are skipped.
std::wstring utf8_to_wide(const std::string& text) {
    std::wstring out;
    for (std::size_t i = 0; i < text.size();) {
        const unsigned char lead = static_cast<unsigned char>(text[i]);
        std::uint32_t cp = 0;
        std::size_t len = 1;
        if (lead < 0x80) {
            cp = lead;
        } else if ((lead & 0xE0) == 0xC0 && i + 1 < text.size()) {
            cp = ((lead & 0x1Fu) << 6) |
                 (static_cast<unsigned char>(text[i + 1]) & 0x3Fu);
            len = 2;
        } else if ((lead & 0xF0) == 0xE0 && i + 2 < text.size()) {
            cp = ((lead & 0x0Fu) << 12) |
                 ((static_cast<unsigned char>(text[i + 1]) & 0x3Fu) << 6) |
                 (static_cast<unsigned char>(text[i + 2]) & 0x3Fu);
            len = 3;
        } else if ((lead & 0xF8) == 0xF0 && i + 3 < text.size()) {
            cp = ((lead & 0x07u) << 18) |
                 ((static_cast<unsigned char>(text[i + 1]) & 0x3Fu) << 12) |
                 ((static_cast<unsigned char>(text[i + 2]) & 0x3Fu) << 6) |
                 (static_cast<unsigned char>(text[i + 3]) & 0x3Fu);
            len = 4;
        } else {
            i += 1;
            continue;
        }
        i += len;
        if (cp <= 0xFFFF) {
            out.push_back(static_cast<wchar_t>(cp));
        } else {
            const std::uint32_t v = cp - 0x10000u;
            out.push_back(static_cast<wchar_t>(0xD800u + (v >> 10)));
            out.push_back(static_cast<wchar_t>(0xDC00u + (v & 0x3FFu)));
        }
    }
    return out;
}

std::wstring candidate_label(const Candidate& c) {
    std::wstring label = utf32_to_wide(c.text);
    if (!c.annotation.empty()) {
        label += L"(";
        label += utf8_to_wide(c.annotation);
        label += L")";
    }
    return label;
}

std::wstring small_number(std::size_t value) {
    wchar_t buf[16] = {};
    int pos = 15;
    if (value == 0) {
        buf[--pos] = L'0';
    } else {
        while (value != 0 && pos > 0) {
            buf[--pos] = static_cast<wchar_t>(L'0' + (value % 10));
            value /= 10;
        }
    }
    return std::wstring(buf + pos, buf + 16);
}

}  // namespace

void CandidateWindow::update(HINSTANCE inst, const wchar_t* class_name,
                             const CandidatePager& pager, bool full_glyph,
                             const Settings& settings) {
    if (pager.empty()) {
        lines_.clear();
        hide();
        return;
    }

    std::vector<std::wstring> next;
    const Candidate* begin = pager.page_begin();
    const std::size_t count = pager.page_size();
    next.reserve(count + 1);

    if (settings.candidate_layout == CandidateLayout::Horizontal) {
        std::wstring row;
        for (std::size_t i = 0; i < count; ++i) {
            if (!row.empty()) row += L"  ";
            row.push_back(static_cast<wchar_t>(L'1' + i));
            row += L". ";
            row += candidate_label(begin[i]);
        }
        next.push_back(std::move(row));
    } else {
        for (std::size_t i = 0; i < count; ++i) {
            std::wstring line;
            line.push_back(static_cast<wchar_t>(L'1' + i));
            line += L". ";
            line += candidate_label(begin[i]);
            next.push_back(std::move(line));
        }
    }

    std::wstring footer = L"  -  ";
    footer += small_number(pager.page() + 1);
    footer += L"/";
    footer += small_number(pager.page_count());
    footer += L"  +";
    next.push_back(std::move(footer));

    // Size 12pt -> the historical 16 px; keep the same floor for a corrupt
    // settings blob that somehow bypassed Settings::deserialize().
    const int font_height = static_cast<int>(settings.ui_font_size) + 4;
    const std::size_t safe_height =
        font_height >= 8 && font_height <= 128 ? static_cast<std::size_t>(font_height)
                                               : 16;

    // Same dedupe as before, now including the presentation settings: a
    // [快]/[全] flip or a settings edit changes rendering without changing the
    // candidate text, so it must count as a change too.
    const bool content_changed = next != lines_ ||
                                 full_glyph != full_glyph_ ||
                                 settings.candidate_layout != layout_ ||
                                 settings.candidate_color != text_color_ ||
                                 safe_height != font_height_;
    lines_.swap(next);
    full_glyph_ = full_glyph;
    layout_ = settings.candidate_layout;
    text_color_ = settings.candidate_color;
    font_height_ = safe_height;

    if (!ensure_created(inst, class_name, L"", 160,
                        static_cast<int>(lines_.size() * line_height_) + 8)) {
        return;
    }
    set_font_pixel_height(static_cast<int>(font_height_));

    if (content_changed) {
        HDC dc = GetDC(hwnd_);
        if (dc != nullptr) {
            int max_width = 0;
            for (const auto& line : lines_) {
                const int width = measure_text_runs(dc, line.c_str(),
                                                    line.size(), full_glyph_);
                if (width > max_width) max_width = width;
                const HGDIOBJ old = font_ != nullptr ? SelectObject(dc, font_) : nullptr;
                SIZE size{};
                if (GetTextExtentPoint32W(dc, line.c_str(),
                                          static_cast<int>(line.size()), &size)) {
                    if (size.cy > 0) line_height_ = static_cast<std::size_t>(size.cy + 4);
                }
                if (old != nullptr) SelectObject(dc, old);
            }
            ReleaseDC(hwnd_, dc);

            const int width = max_width + 20;
            const int height = static_cast<int>(lines_.size() * line_height_) + 8;
            if (width > 16 && height > 16) {
                width_ = width;
                height_ = height;
            }
        }
        // The size is applied together with the position by place_windows().
        InvalidateRect(hwnd_, nullptr, TRUE);
        note_invalidate();
    }

    show();
}

void CandidateWindow::on_paint(HDC dc, const RECT& client) {
    FillRect(dc, &client,
             reinterpret_cast<HBRUSH>(GetStockObject(LTGRAY_BRUSH)));
    if (lines_.empty()) return;

    SetBkMode(dc, TRANSPARENT);
    const std::uint32_t c = text_color_;
    const COLORREF color = c == 0
                               ? RGB(0, 0, 0)
                               : RGB((c >> 16) & 0xFF, (c >> 8) & 0xFF, c & 0xFF);
    SetTextColor(dc, color);

    int y = 4;
    for (const auto& line : lines_) {
        // draw_text_runs selects the baseline font for [快] / None runs and
        // the cached WenJin plane fonts for [全] CJK, restoring each after.
        draw_text_runs(dc, 8, y, line.c_str(), line.size(), full_glyph_);
        y += static_cast<int>(line_height_);
    }
}

}  // namespace ui
}  // namespace imfw
