// imfw — reusable input-method framework for RosPinyin
// SPDX-License-Identifier: MIT
// See LICENSE and NOTICE.txt at the repository root.
//
// A2-4: Haiku per-client session store. See session_store_haiku.cpp for the
// BMessenger-keyed design (the Haiku counterpart of the Win32 HIMC store).

#pragma once

#include <imfw/session_state.hpp>

#include <Messenger.h>

namespace imfw {

// Get or create the state for the client identified by `key` (the be:reply_to
// messenger). Never returns nullptr. Thread-safe; callers must not hold the
// pointer across a release_session() for the same key.
ImeSessionState* acquire_session(const BMessenger& key);

// Drop the state for `key` (on B_INPUT_METHOD_STOPPED).
void release_session(const BMessenger& key);

// Refresh scheme data, then drop all sessions so the next key rebuilds
// engines against fresh data. Data-first, same hazard note as Win32.
void reload_sessions();

// Extract the session key from an input-method event message. Returns B_OK
// when `out` is filled; callers must check the return before using it.
status_t session_key_from(const BMessage* message, BMessenger& out);

}  // namespace imfw
