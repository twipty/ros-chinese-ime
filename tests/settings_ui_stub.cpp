// imfw — reusable IMM32 input-method framework for ReactOS
// SPDX-License-Identifier: MIT
// See LICENSE and NOTICE.txt at the repository root.
//
// Host-side stub for imfw::edit_settings(). On a Windows build host CMake
// defines IMFW_HAS_WIN32_UI on imfw-engine (the .ime links the real dialog
// from settings_dialog_win.cpp), which compiles the core's no-dialog stub
// out. The host suite must stay Windows-free, so it supplies its own
// no-dialog definition here instead of linking the Win32 UI library.

#include <imfw/settings_ui.hpp>

namespace imfw {

bool edit_settings(void* parent, Settings* inout) {
    (void)parent;
    (void)inout;
    return false;
}

}  // namespace imfw
