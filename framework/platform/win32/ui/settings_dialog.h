// RosPinyin - Simplified Chinese pinyin IME for ReactOS
// SPDX-License-Identifier: MIT
// See LICENSE and NOTICE.txt at the repository root.
//
// M6: the unified settings dialog (WBS 7.1). One modal window reachable from
// the three entries (toolbar menu, IME property string, start-menu shortcut).
// It edits an imfw::Settings VALUE OBJECT passed in by the caller; reading and
// writing the persistence store stays in the pinyin host layer, so this Win32
// layer never depends on a scheme plugin. The eight feature-level items owner
// deferred to "待排期" (双拼/u 模式/v 模式/自定义短语/简繁/导入导出词库/拼音
// 纠错/模糊音) are shown as DISABLED placeholders — no fake switches.

#pragma once

#include <imfw/settings.hpp>

#include <windows.h>

#include <cstddef>

namespace imfw {
namespace ui {

// Everything in the dialog that varies with the assembled product. The
// framework owns the five real preference fields; the Scheme owns its window
// class, caption and (optional) list of disabled placeholder features. No
// product name is baked into this TU, so two IME DLLs can coexist.
struct SettingsDialogOptions {
    const wchar_t* window_class = nullptr;   // required on Win32
    const wchar_t* title = nullptr;          // nullptr = neutral "设置"
    const wchar_t* const* deferred_items = nullptr;
    std::size_t deferred_count = 0;          // 0 = omit the whole section
};

// Modal edit of `inout`. Returns true and leaves the edited values in `inout`
// when the user presses OK; returns false (leaving `inout` untouched) on Cancel
// or if the window could not be created. `parent` may be nullptr.
//
// The dialog is created lazily on first call, never in DllMain (M0 red line).
// An empty `options.window_class` makes the call fail loudly instead of
// registering a second IME's window class under a shared, colliding name.
bool show_settings_dialog(HINSTANCE inst, HWND parent, Settings* inout,
                          const SettingsDialogOptions& options);

}  // namespace ui
}  // namespace imfw
