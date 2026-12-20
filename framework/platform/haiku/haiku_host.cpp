// imfw — reusable input-method framework for RosPinyin
// SPDX-License-Identifier: MIT
// See LICENSE and NOTICE.txt at the repository root.
//
// A2-3: Haiku Host implementation. The portable key policy calls show()/hide()
// with a UTF-8 composition and its segments; this adapter turns that into the
// B_INPUT_METHOD_EVENT protocol the input_server delivers to the client view.
//
// Wire format (verified against Haiku's Input.h and pen add-on):
//   what          = B_INPUT_METHOD_EVENT
//   be:opcode     = B_INPUT_METHOD_STARTED / CHANGED / STOPPED / LOCATION_REQUEST
//   be:string     = composition (UTF-8)
//   be:clause_start / be:clause_end = int32 arrays, UTF-8 byte offsets
//   be:selection  = caret byte offset within the composition
//   be:reply_to   = the client BMessenger (set by input_server on inbound events)
//
// The clause offsets are the UTF-8 byte offsets already produced by the
// engine's Result::segments (plan §8 open question 3): we accumulate each
// segment's byte length, so no UTF-8 <-> UTF-16 conversion happens here.
//
// `send_opcode()` does not own the BMessage: the enqueue callback takes
// ownership (EnqueueMessage copies and deletes it), matching input_server's
// contract.

#include "haiku_host.h"
#include "timing_probe.h"

#include <imfw/scheme.hpp>
#include <imfw/trace_stamp.hpp>

#include <Input.h>       // B_INPUT_METHOD_EVENT, input_method_op
#include <Message.h>

#include <string>
#include <vector>

namespace imfw {

void HaikuHost::set_reply_target(const BMessenger& target) {
    fReplyTarget = target;
    fReplyTargetValid = true;
}

bool HaikuHost::has_reply_target() const { return fReplyTargetValid; }

bool HaikuHost::in_transaction() const { return fInTransaction; }

void HaikuHost::begin_transaction() {
    fStoppedPending = false;  // a fresh transaction supersedes a deferred close
    if (fInTransaction || !fReplyTargetValid) return;
    // Be Book: STARTED opens an input transaction. be:reply_to is OUR messenger
    // so the client can send LOCATION_REQUEST replies back to us. BeCJK does
    // exactly this when the first accepted key arrives.
    auto* message = new BMessage();
    message->AddMessenger("be:reply_to", fReplyTarget);
    send_opcode(B_INPUT_METHOD_STARTED, message);
    fInTransaction = true;
}

void HaikuHost::end_transaction() {
    fStoppedPending = false;
    if (!fInTransaction) return;
    send_opcode(B_INPUT_METHOD_STOPPED, new BMessage());
    fInTransaction = false;
}

void HaikuHost::flush_stopped() {
    // Emit the STOPPED that hide() deferred, if the transaction is still open.
    end_transaction();
}

void HaikuHost::set_enqueue(Enqueue enqueue, void* context) {
    fEnqueue = enqueue;
    fContext = context;
}

bool HaikuHost::is_open() { return fOpen; }

void HaikuHost::set_open(bool open) { fOpen = open; }

void HaikuHost::send_opcode(int32 opcode, BMessage* payload) {
    if (fEnqueue == nullptr || payload == nullptr) {
        delete payload;
        return;
    }
    payload->what = B_INPUT_METHOD_EVENT;
    payload->AddInt32("be:opcode", opcode);
    // Every IM event in a transaction advertises our reply messenger; STARTED
    // seeds it, CHANGED/LOCATION_REQUEST repeat it so the client always knows
    // where to send its replies. (BeCJK sets be:reply_to on STARTED only, but
    // repeating it is harmless and robust across client implementations.)
    if (fReplyTargetValid) payload->AddMessenger("be:reply_to", fReplyTarget);
    {
        TP_PHASE("Host.send_opcode.enqueue");
        fEnqueue(payload, fContext);  // callback takes ownership
    }
    // The sink (EnqueueMessage) takes ownership and deletes the message.
}

void HaikuHost::show(const std::string& composition,
                     const std::vector<std::string>& segments,
                     const CandidatePager& pager) {
    (void)pager;  // candidate rendering is A3; A2 shows composition only.
    // No client gate: the method drives the transaction itself. A CHANGED is
    // only meaningful inside an open transaction, so open one lazily if a
    // caller feeds a composition before begin_transaction().
    if (!fInTransaction) begin_transaction();

    auto* message = new BMessage();
    message->AddString("be:string", composition.c_str());
    // BeCJK sets be:confirmed explicitly on every CHANGED (false while
    // composing). Match it so an aware view never has to guess the default.
    message->AddBool("be:confirmed", false);

    // Accumulate UTF-8 byte offsets. A segment boundary is the end of one
    // slice; clause_start/end are inclusive byte ranges per Haiku's protocol.
    std::size_t offset = 0;
    for (const std::string& segment : segments) {
        const std::size_t next = offset + segment.size();
        if (next > offset) {
            message->AddInt32("be:clause_start",
                              static_cast<int32>(offset));
            message->AddInt32("be:clause_end",
                              static_cast<int32>(next - 1));
        }
        offset = next;
    }
    // be:selection is a two-element int32 array (start, end). BTextView reads
    // index 0 and 1; a single value leaves the caret range undefined. During
    // composition the caret sits at the end of the string (BeCJK adds
    // strlen(Display()) twice when there is no active candidate selection).
    const int32 caret = static_cast<int32>(composition.size());
    message->AddInt32("be:selection", caret);
    message->AddInt32("be:selection", caret);

    send_opcode(B_INPUT_METHOD_CHANGED, message);
}

void HaikuHost::commit(const std::string& text) {
    // CRITICAL ORDERING (owner 2026-12-20 "nihao + 你好" bug): the portable
    // apply_commit() already called hide() from inside handle_key(). Our hide()
    // now only MARKS the close pending -- it must NOT emit STOPPED yet, because
    // BTextView deletes fInline on STOPPED, and a confirmed CHANGED received
    // afterwards is dropped (fInline == NULL), leaving raw "nihao" in the
    // buffer. Here we send the confirmed CHANGED FIRST while fInline is still
    // active (so BTextView's DeleteText removes "nihao"), then flush STOPPED.
    if (!fInTransaction) begin_transaction();  // raw commit with no show()

    auto* message = new BMessage();
    message->AddString("be:string", text.c_str());
    message->AddBool("be:confirmed", true);
    // BeCJK::Refresh() confirmed branch (the reference implementation that
    // works on real Haiku): NO clause fields on confirm -- clauses are only
    // emitted while composing (Confirmed() == CONFIRMED_NONE). be:selection
    // is an ARRAY of TWO int32 values (start, end); BTextView reads
    // FindInt32("be:selection", 0/1). A single value leaves the end undefined
    // and the view cannot replace the inline range correctly -- that left the
    // raw "nihao" on screen while still inserting "你好" (owner 2026-12-20).
    // Both values are UTF-8 byte offsets (BeCJK uses strlen(Display())).
    const int32 caret = static_cast<int32>(text.size());
    message->AddInt32("be:selection", caret);
    message->AddInt32("be:selection", caret);
    send_opcode(B_INPUT_METHOD_CHANGED, message);
    flush_stopped();  // STOPPED only AFTER the view replaced the inline string
}

void HaikuHost::hide() {
    // Defer the STOPPED: apply_commit() calls hide() before the Haiku adapter
    // gets to emit its confirmed CHANGED. Committing cancels the pending close
    // by flushing it after CHANGED; a pure cancel (Escape / toggle) reaches
    // end_transaction() through the add-on instead. If neither happens, the
    // next begin_transaction() supersedes it. Never leave a transaction open
    // past a real hide with no follow-up: input_server lifecycle hooks call
    // end_transaction() on deactivation.
    fStoppedPending = true;
}

bool HaikuHost::show_all_glyphs() const { return fFullGlyph; }

void HaikuHost::toggle_glyph_mode() { fFullGlyph = !fFullGlyph; }

}  // namespace imfw
