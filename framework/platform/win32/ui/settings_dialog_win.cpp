// imfw — reusable IMM32 input-method framework for ReactOS
// SPDX-License-Identifier: MIT
// See LICENSE and NOTICE.txt at the repository root.
//
// Win32 implementation of imfw::edit_settings(). The only bridge between the
// platform-free Scheme::configure() hook and the dialog in settings_dialog.cpp;
// reading/writing the persisted blob stays in the pinyin scheme, so this file
// still does not depend on any scheme plugin.

#include "ime_host.h"
#include "settings_dialog.h"

#include <imfw/scheme.hpp>
#include <imfw/settings_ui.hpp>

#include <windows.h>

namespace imfw {

bool edit_settings(void* parent, Settings* inout) {
    if (inout == nullptr) return false;
    // The dialog is shared; its identity and deferred-feature list are not.
    // Both come from the assembled Scheme, so no product name is compiled
    // into the framework and two IME DLLs never fight over one window class.
    const Scheme& scheme = scheme_instance();
    ui::SettingsDialogOptions options;
    options.window_class = scheme.settings_dialog_class();
    options.title = scheme.settings_title();
    options.deferred_items =
        scheme.deferred_settings_items(&options.deferred_count);
    return ui::show_settings_dialog(g_hInst, static_cast<HWND>(parent), inout,
                                    options);
}

}  // namespace imfw
