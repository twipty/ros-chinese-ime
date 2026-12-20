// imfw — reusable input-method framework for RosPinyin
// SPDX-License-Identifier: MIT
// See LICENSE and NOTICE.txt at the repository root.
//
// A2-4: per-client session store for the Haiku input_server add-on.
//
// Win32 keys sessions by HIMC (rpimm::InputContext). Haiku has no HIMC: the
// identity of the client text view is the BMessenger carried in `be:reply_to`
// of the B_INPUT_METHOD_EVENT messages (plan §4 session-key mapping). A
// STARTED event creates the session, STOPPED releases it.
//
// The state itself stays portable (imfw/session_state.hpp). This file only
// owns the map from BMessenger -> ImeSessionState, exactly as the Win32
// session_store.cpp owns the map from HIMC -> ImeSessionState. The engine is
// built by the scheme (create_engine) and seeded from its settings, identical
// to the Win32 path, so both platforms share one engine-construction policy.
//
// BLocker is used instead of std::mutex: like the Win32 CRITICAL_SECTION note,
// the add-on is loaded by input_server early and must not drag extra CRT
// threading dependencies into the add-on.

#include "session_store_haiku.h"
#include "timing_probe.h"

#include <imfw/scheme.hpp>

#include <Autolock.h>
#include <Locker.h>
#include <Message.h>
#include <Messenger.h>

#include <map>
#include <memory>

namespace imfw {
namespace {

class Store {
public:
    Store() : fLocker("rospinyin sessions") {}

    // Never returns nullptr. Called on STARTED (and lazily on any key whose
    // messenger has no session yet, so a missed STARTED cannot crash us).
    ImeSessionState* acquire(const BMessenger& key) {
        BAutolock lock(fLocker);
        auto& slot = fStates[key];
        if (!slot) {
            TP_PHASE("Session.new_state");
            slot = std::make_unique<ImeSessionState>();
            {
                // First call builds the function-local-static PinyinScheme:
                // reads rospinyin.dat + lexicon, SHA-256, builds ~25k map/set
                // nodes. This is THE cold-start suspect; time it explicitly.
                TP_PHASE("Session.scheme_instance");
                imfw::Scheme& scheme = scheme_instance();
                TP_PHASE("Session.create_engine");
                slot->engine = scheme.create_engine();
            }
            apply_settings_to_session(*slot, scheme_instance().settings());
        }
        return slot.get();
    }

    void release(const BMessenger& key) {
        BAutolock lock(fLocker);
        fStates.erase(key);
    }

    void reload() {
        BAutolock lock(fLocker);
        // Data-first, same as Win32: refresh the scheme before dropping
        // sessions so a failed reload leaves the old sessions consistent.
        scheme_instance().reload_data();
        fStates.clear();
    }

private:
    BLocker fLocker;
    std::map<BMessenger, std::unique_ptr<ImeSessionState>> fStates;
};

Store& store() {
    static Store instance;  // constructed on first event, never at load time
    return instance;
}

// Pull be:reply_to out of an input-method event. Returns B_OK only when the
// message carries a valid target messenger; callers must check before using.
status_t reply_target_of(const BMessage* message, BMessenger& out) {
    if (message == nullptr) return B_BAD_VALUE;
    return message->FindMessenger("be:reply_to", &out);
}

}  // namespace

ImeSessionState* acquire_session(const BMessenger& key) {
    return store().acquire(key);
}

void release_session(const BMessenger& key) { store().release(key); }

void reload_sessions() { store().reload(); }

status_t session_key_from(const BMessage* message, BMessenger& out) {
    return reply_target_of(message, out);
}

}  // namespace imfw
