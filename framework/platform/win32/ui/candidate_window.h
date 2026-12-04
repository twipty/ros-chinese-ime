// RosPinyin - Simplified Chinese pinyin IME for ReactOS
// SPDX-License-Identifier: MIT
//
// Candidate list window, WBS 3.3.2/3.3.3. Renders the current CandidatePager
// page with 1..9 numbering and a prev/next page hint.

#pragma once

#include "ui_window.h"
#include <imfw/candidate_pager.hpp>
#include <imfw/settings.hpp>

#include <string>
#include <vector>

namespace imfw {
namespace ui {

class CandidateWindow final : public UiWindow {
public:
    // class_name comes from the Scheme. Rebuilds the page view; an empty
    // pager hides the window.
    // full_glyph is ImeSessionState::full_glyph -- only [全] mode splits the
    // candidate text into WenJin plane fonts; [快] keeps the single-font path.
    void update(HINSTANCE inst, const wchar_t* class_name,
                const CandidatePager& pager, bool full_glyph,
                const Settings& settings);

protected:
    void on_paint(HDC dc, const RECT& client) override;

private:
    std::vector<std::wstring> lines_;
    std::size_t line_height_ = 18;
    bool full_glyph_ = false;
    CandidateLayout layout_ = CandidateLayout::Horizontal;
    std::uint32_t text_color_ = 0;  // 0 = theme default (black)
    std::size_t font_height_ = 16;
};

}  // namespace ui
}  // namespace imfw
