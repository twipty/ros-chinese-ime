// RosXingMa - shape-code IME for ReactOS
// SPDX-License-Identifier: MIT
// See LICENSE and NOTICE.txt at the repository root.
//
// Windows-free contract test for the shape product's Scheme. It pins the
// three S0 decisions (Sentence hidden, no deferred items, per-product file
// stem) plus the shared-UI identity that keeps two IMEs from colliding in
// one process. No Win32 header and no UI library is involved.

#include <roxingma/settings_store.hpp>
#include <roxingma/shape_scheme.hpp>

#include <imfw/scheme.hpp>

#include <cstdio>
#include <cwchar>
#include <string>

namespace {

int failures = 0;

void check(bool ok, const char* message) {
    if (ok) return;
    std::fprintf(stderr, "shape scheme contract: %s\n", message);
    ++failures;
}

}  // namespace

int main() {
    roxingma::clear_settings_for_test();
    const roxingma::ShapeScheme scheme;

    // Defaults: the framework's value object must not inherit pinyin state.
    const imfw::Settings s = scheme.settings();
    check(s.candidate_count == 9, "default candidate count");
    check(!s.fullwidth, "halfwidth default");
    check(s.sentence_enabled, "sentence setting defaults on (button is hidden)");
    check(s.force_english_punctuation == false, "Chinese punctuation default");

    // Capability, not state: sentence must be removed from the strip while
    // the shared soft keyboard stays available.
    const imfw::Scheme::UiCapabilities caps = scheme.ui_capabilities();
    check(!caps.sentence, "shape IME hides the Sentence button");
    check(caps.soft_keyboard, "shape IME keeps the soft keyboard");

    // Branding is a scheme property; the framework stays neutral.
    check(scheme.accent_rgb() == 0x007C17DF, "shape brand accent");
    check(std::string(scheme.settings_file_stem()) == "roxingma-settings.dat",
          "per-product settings file");
    check(std::wstring(scheme.settings_title()) == L"RosXingMa 设置",
          "per-product dialog title");

    // Shared UI identity: distinct from pinyin's historic class names. The
    // 15-character IMM32 limit applies to ImeInquire's ui_server_class only;
    // these two are registered directly with RegisterClassExW and may be
    // longer (ShapeScheme pins the IMM32 four with static_assert).
    check(scheme.soft_keyboard_class() != nullptr &&
              scheme.soft_keyboard_class()[0] != L'\0',
          "soft-key class is named");
    check(scheme.settings_dialog_class() != nullptr &&
              scheme.settings_dialog_class()[0] != L'\0',
          "settings class is named");
    check(std::wstring(scheme.soft_keyboard_class()) != L"RosPinyinSoftKey",
          "soft-key class is not pinyin's");
    check(std::wstring(scheme.settings_dialog_class()) != L"RosPinyinSettingsDlg",
          "settings class is not pinyin's");

    // S0 decision: no pinyin placeholders in the shape settings dialog.
    std::size_t deferred = 99;
    const wchar_t* const* items = scheme.deferred_settings_items(&deferred);
    check(deferred == 0, "empty deferred-feature list");
    check(items == nullptr, "no borrowed placeholder table");

    // The punctuation toggle writes through the same aggregate the dialog
    // edits; a second read must see the new value.
    check(scheme.toggle_punctuation_mode(), "toggle flips to English punctuation");
    check(scheme.settings().force_english_punctuation,
          "toggled value survives a settings reload");
    check(!scheme.toggle_punctuation_mode(), "toggle flips back");

    return failures == 0 ? 0 : 1;
}
