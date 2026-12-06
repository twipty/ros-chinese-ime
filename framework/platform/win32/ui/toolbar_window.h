// imfw — reusable IMM32 input-method framework for ReactOS
// SPDX-License-Identifier: MIT
// See LICENSE and NOTICE.txt at the repository root.
//
// M6/P9: the clickable floating toolbar. The owner rejected the text caption:
// it now draws seven icon buttons ONLY (language, width, punctuation language,
// glyph tier, sentence, settings, keyboard). Each icon itself is the status
// indicator -- fill and colour carry 开/关, 全角/半角, 中/英标点, [快]/[全] --
// so the strip stays compact. Clicks still report one ToolbarAction; this
// window never touches an IMM32 handle or a session.

#pragma once

#include "toolbar.h"

#include "toolbar_state.hpp"

#include <windows.h>

namespace imfw {
namespace ui {

enum class ToolbarAction {
    ToggleOpen,
    ToggleWidth,
    TogglePunctuation,
    ToggleGlyph,
    ToggleSentence,
    OpenSettings,
    ToggleKeyboard,
};

class ToolbarWindow final : public Toolbar {
public:
    using ActionHandler = void (*)(ToolbarAction action, void* context);
    // R15: right-clicking the keyboard icon selects one of the 13 soft-key
    // categories. The page index is passed explicitly instead of adding 13
    // ToolbarAction values; the normal click handler is unchanged.
    using PageHandler = void (*)(int page_index, void* context);

    // The handler and context are stored, not owned. nullptr handler = clicks
    // are ignored (read-only toolbar, e.g. a scheme that opts out of P9).
    void set_handler(ActionHandler handler, void* context) noexcept {
        handler_ = handler;
        context_ = context;
    }

    void set_page_handler(PageHandler handler, void* context) noexcept {
        page_handler_ = handler;
        page_context_ = context;
    }

    // One call owns all seven icon states plus the capability mask. A change
    // repaints the strip; the dock width follows the number of visible icons
    // (a scheme without sentence support gets a six-button strip).
    void set_state(const ToolbarState& state);

protected:
    int measure_width() const override;
    void on_paint(HDC dc, const RECT& client) override;
    void on_click(int x, int y, bool right_button) override;
    // 2026-12-02: the whole strip (icons included) uses the OS caption drag
    // (WM_NCLBUTTONDOWN/HTCAPTION); a short press still dispatches a click.
    bool draggable_by_client() const override { return true; }
    void on_user_move() override;

private:
    int button_x() const;
    // Slot -> ToolbarIcon, skipping hidden buttons. The strip lays out only
    // the visible slots so hiding one leaves no gap.
    int icon_at(int slot) const;
    int visible_count() const noexcept;
    bool hit_button(int x, int y, int* index) const;
    void dispatch(ToolbarAction action);
    void show_context_menu(int x, int y, int button_index);

    ActionHandler handler_ = nullptr;
    void* context_ = nullptr;
    PageHandler page_handler_ = nullptr;
    void* page_context_ = nullptr;
    // Brand default: halfwidth, Chinese punctuation, [快], sentence on.
    bool active_[kToolbarIconCount] = {true, false, true, false, true, false, false};
    // All buttons are shown until a Scheme reports a missing capability.
    bool shown_[kToolbarIconCount] = {true, true, true, true, true, true, true};
    COLORREF accent_ = RGB(0xB8, 0x02, 0x59);
};

}  // namespace ui
}  // namespace imfw
