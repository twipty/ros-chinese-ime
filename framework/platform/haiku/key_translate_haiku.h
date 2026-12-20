// imfw — reusable input-method framework for RosPinyin
// SPDX-License-Identifier: MIT
//
// A1-2: Haiku -> imfw key translation. The native message is a BMessage with
// what == B_KEY_DOWN / B_KEY_UP; this layer turns it into a KeyEvent without
// naming any VK constant (Haiku's `bytes` are already UTF-8, so no VK table is
// needed). Kept as a narrow header so the add-on and a host-side test can both
// include the declaration without pulling Haiku kit headers into core.

#pragma once

#include <imfw/host.hpp>   // KeyEvent, KeyKind

class BMessage;

namespace imfw {
namespace haiku {

// Translate one key message. Returns a KeyEvent with ch filled from `bytes`
// (first UTF-8 code point) and ctrl/alt from `modifiers`; `kind` maps the
// framework-owned keys (Backspace/Escape/Enter/Shift) and key_up from the
// message `what`. A1 only logs the result; A2 will feed it to handle_key().
KeyEvent key_event_from(const BMessage* message);

}  // namespace haiku
}  // namespace imfw
