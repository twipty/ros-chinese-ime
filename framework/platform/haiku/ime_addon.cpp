// imfw — reusable input-method framework for RosPinyin
// SPDX-License-Identifier: MIT
// See LICENSE and NOTICE.txt at the repository root.
//
// The Haiku input_server add-on. A1 proved the add-on loads, unloads and sees
// keys; A2 (this revision) wires the portable engine in:
//   * Filter() translates B_KEY_DOWN -> KeyEvent -> wants_key/handle_key,
//     the SAME policy the Win32 .ime runs (framework/src/host_key.cpp);
//   * the composition is shown through HaikuHost via B_INPUT_METHOD_CHANGED
//     (be:string + be:clause_start/end);
//   * committed text is delivered as B_INPUT_METHOD_CHANGED(be:confirmed=true)
//     so the aware view replaces its blue inline composition with the final
//     text (a raw B_KEY_DOWN leaves the pinyin letters in the buffer).
//
// Lifecycle / startup red line (plan §5 A1, §8 risk 7):
//   * InitCheck() only reads local state; no Media/Network, no file I/O.
//     The scheme/data is built lazily on the first key, never at load time.
//   * MethodActivated(bool) records the active flag and keeps the Host's
//     open state in sync (plan §5 A2-3: "MethodActivated + 本地标志").
//   * Filter() holds the add-on BLocker for the whole message, mirroring the
//     per-context serialization IMM32 gives the Win32 host for free.
//
// Add-on entry (Haiku Book / Be Book):
//   extern "C" _EXPORT BInputServerMethod* instantiate_input_method();

#include "key_translate_haiku.h"
#include "haiku_host.h"
#include "session_store_haiku.h"
#include "timing_probe.h"

#include <imfw/host.hpp>
#include <imfw/scheme.hpp>
#include <imfw/utf8.hpp>
#include <rospinyin/scheme.hpp>

#include <add-ons/input_server/InputServerMethod.h>

#include <BeBuild.h>        // _EXPORT
#include <Autolock.h>
#include <Input.h>          // B_INPUT_METHOD_EVENT, input_method_op
#include <List.h>           // BList
#include <Locker.h>
#include <Message.h>
#include <Messenger.h>
#include <String.h>
#include <syslog.h>         // syslog() log sink

#include <cstdio>
#include <string>

namespace {

// 16x16 8-bit icon built from the standard BeOS palette (index 0 = black,
// index 255 = white). The Be Book requires this for the Deskbar input-method
// menu; a NULL icon leaves RosPinyin with no selectable entry there.
const uchar kRosPinyinIcon[16 * 16] = {
    255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
    255, 255, 255, 255, 255, 255,   0,   0,   0,   0, 255, 255, 255, 255, 255, 255,
    255, 255,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0, 255, 255,
    255, 255,   0, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,   0, 255, 255,
    255, 255,   0, 255,   0,   0,   0,   0,   0,   0,   0,   0, 255,   0, 255, 255,
    255, 255,   0, 255,   0, 255, 255, 255, 255, 255, 255,   0, 255,   0, 255, 255,
    255, 255,   0, 255,   0, 255, 255, 255, 255, 255, 255,   0, 255,   0, 255, 255,
    255, 255,   0, 255,   0, 255, 255, 255, 255, 255, 255,   0, 255,   0, 255, 255,
    255, 255,   0, 255,   0, 255, 255, 255, 255, 255, 255,   0, 255,   0, 255, 255,
    255, 255,   0, 255,   0,   0,   0,   0,   0,   0,   0,   0, 255,   0, 255, 255,
    255, 255,   0, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,   0, 255, 255,
    255, 255,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0,   0, 255, 255,
    255, 255, 255, 255, 255, 255,   0,   0,   0,   0, 255, 255, 255, 255, 255, 255,
    255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
    255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
    255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255,
};

// The enqueue thunk: BInputServerMethod::EnqueueMessage copies then deletes
// the BMessage, so the callback hands ownership off and never keeps the pointer.
status_t enqueue_thunk(BMessage* message, void* context) {
    auto* method = static_cast<BInputServerMethod*>(context);
    return method->EnqueueMessage(message);
}

std::string utf8_from(const std::u32string& text) {
    std::string out;
    for (char32_t cp : text) {
        if (cp <= 0x7F) {
            out.push_back(static_cast<char>(cp));
        } else if (cp <= 0x7FF) {
            out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else if (cp <= 0xFFFF) {
            out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else {
            out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        }
    }
    return out;
}

// Reply target: be:reply_to in B_INPUT_METHOD_STARTED is just a messenger the
// client uses to talk back. A2/A3 consume no replies (candidate window / LOCATION
// anchoring is later), so a default BMessenger is sufficient and SAFE here.
// An earlier revision created a BLooper and Run()/Quit()-ed it inside
// input_server; that crashed the server with SIGILL (__GNU_EH_FRAME_HDR) on
// unload. BeCJK's looper works for it, but we do not need one yet -- avoid it.
class RosPinyinMethod final : public BInputServerMethod {
public:
    RosPinyinMethod();
    ~RosPinyinMethod() override;

    status_t InitCheck() override;
    filter_result Filter(BMessage* message, BList* outList) override;
    status_t MethodActivated(bool active) override;

private:
    void log(const char* what, const char* detail = nullptr) const;

    BLocker fLocker;
    imfw::HaikuHost fHost;
    // One stable session key for the add-on. On Haiku a B_KEY_DOWN carries no
    // client be:reply_to (that field belongs to OUR outbound STARTED), so the
    // Win32-per-HIMC keying has no inbound equivalent. BeCJK likewise keeps a
    // single transaction at a time; V6 (A/B focus isolation) will refine this.
    BMessenger fSessionKey;
    bool fActive = false;
    // session_store_haiku.cpp releases the session on STOPPED, so this flag
    // tracks whether the current session's engine has been on_select(true)'d.
    bool fSessionSelected = false;
};

RosPinyinMethod::RosPinyinMethod()
    : BInputServerMethod("RosPinyin 拼音", kRosPinyinIcon),
      fLocker("rospinyin addon") {
    fHost.set_enqueue(&enqueue_thunk, this);
    // A default BMessenger is a valid *identity token* for both the reply
    // target and the session key even though it is not a live target: A2/A3
    // emit STARTED/CHANGED/STOPPED but consume no inbound replies, so nobody
    // ever posts to it. This avoids creating a BLooper inside input_server --
    // that crashed the server with SIGILL (__GNU_EH_FRAME_HDR) on unload.
    fHost.set_reply_target(BMessenger());
    fSessionKey = BMessenger();
}

RosPinyinMethod::~RosPinyinMethod() = default;

status_t RosPinyinMethod::InitCheck() {
    // Read-only, local: no media servers, no network, no file I/O. Scheme and
    // data are built on the first key (scheme_factory's function-local static
    // and the session's create_engine), never while the loader holds its lock.
    syslog(LOG_INFO, "rospinyin: A2 InitCheck: add-on ready");
    return B_OK;
}

filter_result RosPinyinMethod::Filter(BMessage* message, BList* outList) {
    (void)outList;
    if (message == nullptr) return B_DISPATCH_MESSAGE;

    // Inbound B_INPUT_METHOD_EVENT messages are client replies to OUR looper
    // (LOCATION_REQUEST locations, STOPPED acks); they are not key events and
    // never carry a STARTED we should wait for. BeCJK's method never consumes an
    // inbound STARTED either -- it originates the transaction on the first key.
    if (message->what == B_INPUT_METHOD_EVENT) return B_DISPATCH_MESSAGE;

    if (message->what != B_KEY_DOWN) return B_DISPATCH_MESSAGE;
    if (!fActive || !fHost.has_reply_target()) return B_DISPATCH_MESSAGE;

    const bigtime_t tpT0 = TP_NOW();
    {
        TP_PHASE("Filter.lock");
        BAutolock lock(fLocker);
        // A real Haiku B_KEY_DOWN has no be:reply_to (that field is ours to fill
        // in the outbound STARTED). Key the session on our own stable messenger,
        // never on an inbound field that the client does not supply.
        TP_PHASE("Filter.acquire_session");
        imfw::ImeSessionState* state = imfw::acquire_session(fSessionKey);
        if (state == nullptr) return B_DISPATCH_MESSAGE;

        // The engine contract requires on_select(true) before any feed(), or
        // feed() silently returns an empty Result and every key falls through as
        // English. Win32 does this in activate_session(); Haiku has no ImeSelect,
        // so the first activated key is our single activation point.
        if (state->engine != nullptr && !fSessionSelected) {
            TP_PHASE("Filter.on_select");
            state->engine->on_select(true);
            fSessionSelected = true;
        }

        const imfw::KeyEvent event = imfw::haiku::key_event_from(message);
        // Ownership gate first (same order as ImeProcessKey -> ImeToAsciiEx).
        const bool consume = imfw::wants_key(*state, event, fHost);
        if (!consume && !state->composing) return B_DISPATCH_MESSAGE;

        TP_PHASE("Filter.handle_key");
        const imfw::KeyResult result = imfw::handle_key(*state, event, fHost);
        if (!result.commit.empty()) {
            // Be Book protocol: deliver the final text as CHANGED(be:confirmed=true)
            // so the aware view replaces its blue inline "nihao" with "你".
            // commit() also emits STOPPED. A raw B_KEY_DOWN here would freeze the
            // still-open inline string into the buffer (double text + garbage).
            TP_PHASE("Filter.commit");
            fHost.commit(utf8_from(result.commit));
            TP_MARK("Filter.key.done", tpT0);
            return B_SKIP_MESSAGE;  // we consumed the key and emitted our own text
        }
        // A cancelled composition (Escape / toggle) clears composing but still
        // needs to close the transaction it opened via show(). Use end_transaction()
        // directly: hide() only MARKS a deferred close (reserved for the commit
        // path, where confirmed CHANGED must precede STOPPED).
        if (!state->composing && fHost.in_transaction()) fHost.end_transaction();
        TP_MARK("Filter.key.done", tpT0);
        return state->composing ? B_SKIP_MESSAGE : B_DISPATCH_MESSAGE;
    }
}

status_t RosPinyinMethod::MethodActivated(bool active) {
    // NO SYNCHRONOUS WORK HERE. MethodActivated is called synchronously from
    // the Deskbar menu while the menu is still tracking: any blocking call
    // freezes the whole desktop, not just typing. An earlier revision warmed
    // the code table here via scheme_instance(); measured 8.18 s on QEMU TCG
    // (syslog "scheme warm-up 8177134 us"), which made the first switch look
    // like a hung window. Removed 2026-12-20 (DEF-032 follow-up). The table is
    // built lazily by create_engine() on the first key; DEF-033 (zero-copy
    // view over the already-sorted .dat) removes that cost at the root instead.
    BAutolock lock(fLocker);
    fActive = active;
    fHost.set_open(active);
    if (!active) {
        // Deactivation tears down any in-flight transaction and drops the
        // session so the next activation starts from a clean engine. Use
        // end_transaction() (not hide()) so a deferred close is really emitted.
        fHost.end_transaction();
        imfw::release_session(fSessionKey);
        fSessionSelected = false;
    }
    // Keep the Deskbar method icon/name in sync with the active flag. BeCJK
    // drives SetIcon/SetMenu from this hook; the icon itself is already passed
    // at construction so the entry exists even before first activation.
    SetIcon(kRosPinyinIcon);
    log(active ? "A3 MethodActivated: ON" : "A3 MethodActivated: OFF");
    return BInputServerMethod::MethodActivated(active);
}

void RosPinyinMethod::log(const char* what, const char* detail) const {
    if (detail != nullptr && *detail != '\0') {
        syslog(LOG_INFO, "rospinyin: %s -- %s", what, detail);
    } else {
        syslog(LOG_INFO, "rospinyin: %s", what);
    }
}

}  // namespace

// Haiku-side assembly glue (mirror of ime/scheme_reg.cpp): tell the framework
// which scheme this add-on carries. The function-local static is built on the
// first key query, never at add-on load time (startup red line).
namespace imfw {
Scheme* scheme_factory() {
    static rospinyin::PinyinScheme scheme;
    return &scheme;
}
}  // namespace imfw

extern "C" _EXPORT BInputServerMethod* instantiate_input_method() {
    return new RosPinyinMethod();
}
