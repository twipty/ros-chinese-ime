// RosPinyin TSF frontend - per-context session store and Host adapter
// SPDX-License-Identifier: MIT
//
// T1 counterpart of framework/platform/win32/imm32/session_store.hpp. The
// portable session state and the key policy are shared verbatim; only the
// handle (ITfContext* instead of HIMC) and the popup placement source (TSF
// GetTextExt instead of the IMM32 caret) are different.
//
// The opaque handle is the ITfContext* itself. It is stored as void* so the
// existing popup UI bridge (keyed by rpimm::InputContext == void*) can be
// reused without an IMM32 dependency in the interface.

#pragma once

#include <windows.h>
#include <msctf.h>

#include <imfw/host.hpp>
#include <imfw/session_state.hpp>

#include <memory>

namespace imfw {
namespace tsf {

class TsfHost final : public Host {
public:
    // Called on every acquire so a context reused after focus changes still
    // points at the current context/client id.
    void bind(ImeSessionState* state, ITfContext* context, TfClientId tid);

    bool is_open() override;
    void set_open(bool open) override;
    void show(const std::string& composition,
              const std::vector<std::string>& segments,
              const CandidatePager& pager) override;
    void hide() override;
    bool show_all_glyphs() const override;
    void toggle_glyph_mode() override;
    bool sentence_enabled() const override;
    void toggle_sentence_mode() override;
    bool toggle_character_width() override;

    // Set by an ITfContextView::GetTextExt probe. Cleared on every new
    // composition so a stale rectangle never anchors a later popup.
    void set_anchor(const POINT& anchor);
    void clear_anchor();

private:
    ImeSessionState* state_{nullptr};
    ITfContext* context_{nullptr};
    TfClientId tid_{0};
    bool open_{true};  // Chinese mode on activation, same default as the UI
    bool anchor_valid_{false};
    POINT anchor_{0, 0};
};

struct Session {
    ImeSessionState state;
    TsfHost host;
    // TSF calls OnTestKeyDown before OnKeyDown. imfw::wants_key() carries the
    // Shift latch and hotkey side effects, so it must run once per key; cache
    // the test decision and consume it in OnKeyDown.
    bool test_valid = false;
    bool test_claimed = false;
};

// Never returns nullptr for a non-null context. The engine is created from
// scheme_instance() exactly once per context, just like the IMM32 store.
Session* acquire_session(ITfContext* context, TfClientId tid);
void release_session(ITfContext* context);
void reload_sessions();
void release_all();

}  // namespace tsf
}  // namespace imfw
