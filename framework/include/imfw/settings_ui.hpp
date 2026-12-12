// imfw — reusable IMM32 input-method framework for ReactOS
// SPDX-License-Identifier: MIT
// See LICENSE and NOTICE.txt at the repository root.
//
// M6: the platform-free seam between a Scheme's configure() hook and the
// platform's settings UI. A non-Windows frontend (or a host test) has no
// dialog to show: its implementation returns false and configure() keeps its
// "reload from store and succeed" behaviour. The Win32 assembly supplies the
// stronger implementation that opens settings_dialog.h, so scheme.cpp never
// sees <windows.h> and the host test SUITE stays Windows-free.

// status: draft — M6 shipped a concrete dialog; this seam shape has not settled and may be replaced by real UI

#pragma once

#include <imfw/settings.hpp>

namespace imfw {

// Edit `inout` through the platform's UI. true = OK with edited values,
// false = Cancel / no UI available. `parent` is a platform window handle (or
// nullptr); the Seam deliberately treats it as an opaque void*.
bool edit_settings(void* parent, Settings* inout);

}  // namespace imfw
