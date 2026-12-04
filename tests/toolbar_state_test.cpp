// RosPinyin - Simplified Chinese pinyin IME for ReactOS
// SPDX-License-Identifier: MIT
//
// M6/P9 S2 rework: the toolbar caption is gone; each icon button carries one
// state bit. This pins the ToolbarState -> icon mapping owned by the Win32 UI
// layer (A0-3 pattern: OS-header-free header, explicit include path), so a
// dropped status bit fails on the host before the IME is ever built. R11 adds
// the dedicated punctuation-language bit: it must be independent of the
// ASCII-width bit (that was the original confusion).

#include <toolbar_state.hpp>

#include <cstdio>

namespace {

int failures = 0;

void check(bool condition, const char* what) {
    if (!condition) {
        std::fprintf(stderr, "toolbar state test failed: %s\n", what);
        ++failures;
    }
}

}  // namespace

int main() {
    using imfw::ToolbarIcon;
    using imfw::ToolbarState;

    check(imfw::kToolbarIconCount == 7, "seven icon buttons");
    check(static_cast<int>(ToolbarIcon::Punctuation) == 2,
          "punctuation sits between Width and Glyph (brand sheet order)");

    const ToolbarState defaults;
    check(defaults.icon_active(static_cast<int>(ToolbarIcon::Open)),
          "default: Chinese/open");
    check(!defaults.icon_active(static_cast<int>(ToolbarIcon::Width)),
          "default: halfwidth (themed crescent)");
    check(defaults.icon_active(static_cast<int>(ToolbarIcon::Punctuation)),
          "default: Chinese punctuation (rose icon active)");
    check(!defaults.icon_active(static_cast<int>(ToolbarIcon::Glyph)),
          "default: [快] tier0");
    check(defaults.icon_active(static_cast<int>(ToolbarIcon::Sentence)),
          "default: sentence input on");
    check(!defaults.icon_active(static_cast<int>(ToolbarIcon::Settings)),
          "settings is an action, never a state");
    check(!defaults.icon_active(static_cast<int>(ToolbarIcon::Keyboard)),
          "default: soft keyboard hidden");
    check(defaults.accent_rgb == 0,
          "default accent is neutral; the Scheme injects the brand colour");

    ToolbarState changed = defaults;
    changed.open = false;
    changed.fullwidth = true;
    changed.english_punctuation = true;
    changed.full_glyph = true;
    changed.sentence_enabled = false;
    changed.keyboard_visible = true;
    check(!changed.icon_active(static_cast<int>(ToolbarIcon::Open)),
          "toggled: English/closed");
    check(changed.icon_active(static_cast<int>(ToolbarIcon::Width)),
          "toggled: fullwidth from the halfwidth default");
    check(!changed.icon_active(static_cast<int>(ToolbarIcon::Punctuation)),
          "toggled: English punctuation (grey icon)");
    check(changed.icon_active(static_cast<int>(ToolbarIcon::Glyph)),
          "toggled: [全] tier1");
    check(!changed.icon_active(static_cast<int>(ToolbarIcon::Sentence)),
          "toggled: sentence input off");
    check(changed.icon_active(static_cast<int>(ToolbarIcon::Keyboard)),
          "toggled: soft keyboard visible");
    check(!changed.icon_active(static_cast<int>(ToolbarIcon::Settings)),
          "toggled: settings still action-only");
    check(!changed.icon_active(99), "out-of-range icon index is inactive");

    // R11 red-green guard: the two switches that used to be conflated must
    // move one at a time. Neither icon_active value may leak into the other.
    ToolbarState width_only = defaults;
    width_only.fullwidth = !width_only.fullwidth;
    check(width_only.icon_active(static_cast<int>(ToolbarIcon::Punctuation)) ==
              defaults.icon_active(static_cast<int>(ToolbarIcon::Punctuation)),
          "width toggle leaves punctuation icon unchanged");
    ToolbarState punct_only = defaults;
    punct_only.english_punctuation = !punct_only.english_punctuation;
    check(punct_only.icon_active(static_cast<int>(ToolbarIcon::Width)) ==
              defaults.icon_active(static_cast<int>(ToolbarIcon::Width)),
          "punctuation toggle leaves width icon unchanged");

    if (failures != 0) {
        std::fprintf(stderr, "%d toolbar state test(s) failed\n", failures);
        return 1;
    }
    std::printf("RosPinyin toolbar state OK (7 icons)\n");
    return 0;
}
