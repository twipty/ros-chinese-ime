// RosPinyin TSF frontend - session store + Host adapter implementation
// SPDX-License-Identifier: MIT

#include "tsf_session.hpp"

#include "ime_ui.h"  // UiShow / UiShowAt / UiHide, borrowed from the Win32 UI layer

#include <imfw/scheme.hpp>
#include <imfw/utf8.hpp>

#include <map>
#include <memory>
#include <utility>

namespace imfw {
namespace tsf {

void TsfHost::bind(ImeSessionState* state, ITfContext* context, TfClientId tid) {
    state_ = state;
    context_ = context;
    tid_ = tid;
}

bool TsfHost::is_open() { return open_; }

void TsfHost::set_open(bool open) { open_ = open; }

void TsfHost::show(const std::string& composition,
                   const std::vector<std::string>& segments,
                   const CandidatePager& pager) {
    if (state_ == nullptr || context_ == nullptr) return;
    const std::wstring text = utf8_to_wide(composition);
    auto* handle = reinterpret_cast<rpimm::InputContext>(context_);
    if (anchor_valid_) {
        UiShowAt(handle, text.c_str(), segments, pager, state_->full_glyph,
                 anchor_);
    } else {
        UiShow(handle, text.c_str(), segments, pager, state_->full_glyph);
    }
}

void TsfHost::hide() {
    if (context_ == nullptr) return;
    UiHide(reinterpret_cast<rpimm::InputContext>(context_));
}

bool TsfHost::show_all_glyphs() const {
    return state_ != nullptr && state_->full_glyph;
}

void TsfHost::toggle_glyph_mode() {
    if (state_ != nullptr) state_->full_glyph = !state_->full_glyph;
}

bool TsfHost::sentence_enabled() const {
    return scheme_instance().sentence_enabled();
}

void TsfHost::toggle_sentence_mode() { scheme_instance().toggle_sentence_mode(); }

bool TsfHost::toggle_character_width() {
    // The key policy already flipped state.fullwidth for Ctrl+Shift+Space.
    return state_ != nullptr && state_->fullwidth;
}

void TsfHost::set_anchor(const POINT& anchor) {
    anchor_ = anchor;
    anchor_valid_ = true;
}

void TsfHost::clear_anchor() { anchor_valid_ = false; }

namespace {

// CRITICAL_SECTION, not std::mutex: the shipped PE must not drag libwinpthread
// in (same reason as the IMM32 session store). The store is constructed on the
// first key, never in DllMain.
class Store {
public:
    Store() { InitializeCriticalSection(&cs_); }
    ~Store() { DeleteCriticalSection(&cs_); }

    Session* acquire(ITfContext* context, TfClientId tid) {
        if (context == nullptr) return nullptr;
        EnterCriticalSection(&cs_);
        auto& slot = sessions_[context];
        if (!slot) {
            slot = std::make_unique<Session>();
            slot->state.engine = scheme_instance().create_engine();
            // The engine contract requires on_select(true) before any feed();
            // without it PinyinSession::feed() returns {} for every letter
            // (active_ == false), so a TIP that claims keys swallows them all
            // while punctuation -- which bypasses the engine -- still commits.
            // IMM32 does this in activate_session(); TSF has no ImeSelect, so
            // the first acquire is the only activation point we have.
            if (slot->state.engine != nullptr) {
                slot->state.engine->on_select(true);
            }
            apply_settings_to_session(slot->state, scheme_instance().settings());
        }
        slot->host.bind(&slot->state, context, tid);
        Session* result = slot.get();
        LeaveCriticalSection(&cs_);
        return result;
    }

    void release(ITfContext* context) {
        EnterCriticalSection(&cs_);
        sessions_.erase(context);
        LeaveCriticalSection(&cs_);
    }

    void reload() {
        EnterCriticalSection(&cs_);
        scheme_instance().reload_data();  // data first, same contract as IMM32
        sessions_.clear();
        LeaveCriticalSection(&cs_);
    }

    void clear() {
        EnterCriticalSection(&cs_);
        sessions_.clear();
        LeaveCriticalSection(&cs_);
    }

private:
    CRITICAL_SECTION cs_;
    std::map<ITfContext*, std::unique_ptr<Session>> sessions_;
};

Store& store() {
    static Store instance;
    return instance;
}

}  // namespace

Session* acquire_session(ITfContext* context, TfClientId tid) {
    return store().acquire(context, tid);
}

void release_session(ITfContext* context) { store().release(context); }

void reload_sessions() { store().reload(); }

void release_all() { store().clear(); }

}  // namespace tsf
}  // namespace imfw
