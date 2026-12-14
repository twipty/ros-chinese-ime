// RosPinyin TSF frontend - key translation
// SPDX-License-Identifier: MIT

#include "tsf_key_map.hpp"

#include "key_translate.h"  // imfw::win32::key_event_from, the single VK table

namespace imfw {
namespace tsf {

KeyEvent key_event_from(UINT vk, unsigned long lParam, const BYTE* key_state) {
    return win32::key_event_from(vk, lParam, key_state);
}

}  // namespace tsf
}  // namespace imfw
