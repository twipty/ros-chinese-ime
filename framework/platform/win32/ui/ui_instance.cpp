// imfw — Win32 UI module instance handle
// SPDX-License-Identifier: MIT
//
// The composition/candidate windows need the HINSTANCE that registered their
// window classes. This used to live in the IMM32 DllMain object, which made the
// UI library unusable from a second frontend: linking the UI layer pulled the
// IMM32 DllMain object in and collided with the TIP's own entry point.
//
// One definition in the UI library, declared by imm32/ime_host.h, is enough for
// both hosts. Each DllMain assigns it; no window class is registered here.

#include "ime_host.h"

namespace imfw {

HINSTANCE g_hInst = nullptr;

}  // namespace imfw
