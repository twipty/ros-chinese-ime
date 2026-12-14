// RosPinyin TSF frontend - native key -> framework KeyEvent
// SPDX-License-Identifier: MIT
//
// Pure translation: no GetKeyboardState here, so the mapping can be tested
// with a synthetic key-state array. TSF hands us WPARAM/LPARAM just like the
// IMM32 entry points, and the Win32 translator already owns the VK/OEM table.

#pragma once

#include <windows.h>

#include <imfw/host.hpp>

namespace imfw {
namespace tsf {

KeyEvent key_event_from(UINT vk, unsigned long lParam, const BYTE* key_state);

}  // namespace tsf
}  // namespace imfw
