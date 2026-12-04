// RosPinyin - Simplified Chinese pinyin IME for ReactOS
// SPDX-License-Identifier: MIT
// See LICENSE and NOTICE.txt at the repository root.
//
// The non-Windows half of the settings-UI seam. Compiled out in a Win32 build
// (IMFW_HAS_WIN32_UI is set on imfw-engine there) because the Win32 UI library
// defines the same symbol; this is the same "stub vs strong" pattern as the
// dat and settings stores, not a weak-symbol gamble across static libraries.

#include <imfw/settings_ui.hpp>

#if !defined(IMFW_HAS_WIN32_UI)
namespace imfw {

bool edit_settings(void* parent, Settings* inout) {
    (void)parent;
    (void)inout;
    return false;
}

}  // namespace imfw
#endif
