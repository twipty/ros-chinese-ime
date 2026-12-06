// RosXingMa - shape-code IME for ReactOS
// SPDX-License-Identifier: MIT
// See LICENSE and NOTICE.txt at the repository root.
//
// Host-side no-dialog implementation of the settings-UI seam. The production
// implementation lives in the framework's Win32 UI library; host tests must
// stay Windows-free and must not link a window layer just to construct a
// ShapeScheme.

#include <imfw/settings_ui.hpp>

namespace imfw {

bool edit_settings(void* parent, Settings* inout) {
    (void)parent;
    (void)inout;
    return false;
}

}  // namespace imfw
