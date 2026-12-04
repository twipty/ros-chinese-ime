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

#include <imfw/settings_ui.hpp>

#include <windows.h>

namespace imfw {

bool edit_settings(void* parent, Settings* inout) {
    if (inout == nullptr) return false;
    return ui::show_settings_dialog(g_hInst, static_cast<HWND>(parent), inout);
}

}  // namespace imfw
