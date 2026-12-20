// imfw — reusable input-method framework for RosPinyin
// SPDX-License-Identifier: MIT
// See LICENSE and NOTICE.txt at the repository root.
//
// A2-3: the Haiku implementation of imfw::Host. It turns the portable
// composition/segments view into B_INPUT_METHOD_EVENT messages that the
// input_server delivers to the focused client view. No <windows.h>, no IMM32.

#pragma once

#include <imfw/host.hpp>

#include <Messenger.h>

namespace imfw {

class HaikuHost final : public Host {
public:
    // The Be Book / BeCJK protocol: the INPUT METHOD sends B_INPUT_METHOD_STARTED
    // to open a transaction, and puts a messenger in be:reply_to that the client
    // view uses to talk back (LOCATION_REQUEST replies, STOPPED acknowledgements).
    // That messenger points at OUR looper, not at the client -- unlike Win32
    // there is no inbound STARTED for us to consume. set_reply_target() installs
    // it; begin_transaction()/end_transaction() emit the STARTED/STOPPED envelopes.
    void set_reply_target(const BMessenger& target);
    bool has_reply_target() const;

    // Open an input transaction (emits B_INPUT_METHOD_STARTED with be:reply_to
    // = our reply target). Idempotent while a transaction is open.
    void begin_transaction();
    void end_transaction();
    bool in_transaction() const;

    // Confirm the current composition and commit FINAL text to an IME-aware
    // view. Be Book: a B_INPUT_METHOD_CHANGED carrying be:confirmed=true tells
    // BTextView to replace its blue-highlighted inline string with `text` and
    // unhighlight it. This is the ONLY correct way to hand final text to an
    // aware view; a raw B_KEY_DOWN does not replace the inline string, which
    // leaves the pinyin letters in the buffer (owner 2026-12-19 report).
    void commit(const std::string& text);

    // ---- Host -----------------------------------------------------------
    bool is_open() override;
    void set_open(bool open) override;

    // composition is UTF-8; segments are UTF-8 byte slices. Sends
    // B_INPUT_METHOD_CHANGED with be:string + be:clause_start/end + be:selection.
    void show(const std::string& composition,
              const std::vector<std::string>& segments,
              const CandidatePager& pager) override;
    // Deferred STOPPED: the portable apply_commit() calls hide() BEFORE the
    // adapter emits its confirmed CHANGED (the Win32 IMM32 path commits via
    // WM_IME_CHAR and does not care). On Haiku, STOPPED deletes BTextView's
    // fInline, so emitting it first turns the blue "nihao" into plain text and
    // the later confirmed CHANGED can no longer replace it -> "nihao你好".
    // hide() therefore only marks the close pending; commit() flushes it AFTER
    // the confirmed CHANGED. A pure cancel (no commit) still closes normally.
    void hide() override;
    void flush_stopped();

    bool show_all_glyphs() const override;
    void toggle_glyph_mode() override;

    // The message sink is supplied by the add-on (BInputServerMethod::
    // EnqueueMessage). Kept as a callback so this class stays testable
    // without a live input_server: a test injects a spy.
    using Enqueue = status_t (*)(BMessage* message, void* context);
    void set_enqueue(Enqueue enqueue, void* context);

private:
    void send_opcode(int32 opcode, BMessage* payload);

    BMessenger fReplyTarget;    // our looper, advertised in be:reply_to
    bool fReplyTargetValid = false;
    bool fOpen = false;
    bool fFullGlyph = false;
    bool fInTransaction = false;
    bool fStoppedPending = false;  // hide() deferred until commit flush/cancel
    Enqueue fEnqueue = nullptr;
    void* fContext = nullptr;
};

}  // namespace imfw
