// RosPinyin TIP - floating toolbar under TSF (R3/T4)
// SPDX-License-Identifier: MIT
//
// IMM32 shows the toolbar from activate_session() (ImeSelect /
// ImeSetActiveContext) and reads its toggles from acquire_session()/
// Win32Host(). A TIP has neither: Activate/Deactivate/OnSetFocus mark the
// thread's active window here, and the state lives in the per-context TSF
// session (ITfContext* is the session key). The bridge registered below lets
// the shared toolbar window paint and mutate that TSF session instead of an
// IMM32 one; the window itself, its seven icons and the click dispatch are the
// same Win32 UI layer the .ime uses.

#include "tip_internal.hpp"

#include <imfw/host.hpp>
#include <imfw/scheme.hpp>
#include <imfw/settings.hpp>

#include "ime_ui.h"
#include "toolbar_window.h"  // imfw::ui::ToolbarAction (values crossed as int)
#include "tsf_session.hpp"

#include <windows.h>

#include <cstddef>
#include <vector>

namespace rospinyin::tip {
namespace {

using imfw::tsf::Session;

// Defined below; hoisted so the reconciliation helpers can use the same
// thread-level UI handle as the toolbar bridge.
rpimm::InputContext ui_handle(TextService* service);

// DEF-020 A: one slot per active TextService in this process. The tray's
// WM_TIMER walks these slots; a service that is not the foreground one keeps
// its UI hidden instead of adding another notification icon.
struct FocusSlot {
    TextService* service;
    bool shown;
};
std::vector<FocusSlot> g_focus_slots;

FocusSlot* slot_for(TextService* service) {
    for (FocusSlot& slot : g_focus_slots) {
        if (slot.service == service) return &slot;
    }
    return nullptr;
}

void hide_ui(TextService* service) {
    imfw::UiToolbarHide(ui_handle(service));
    imfw::UiHide(ui_handle(service));  // composition + candidates, no new API
    tray_hide(service);
}

// The single show/hide decision. A repeated call with the same answer is a
// no-op, so the watchdog never repaints a toolbar that is already visible.
void toolbar_reconcile(TextService* service) {
    if (service == nullptr) return;
    FocusSlot* slot = slot_for(service);
    if (slot == nullptr) return;
    const bool want = tip_has_foreground_focus(service);
    if (want == slot->shown) return;
    slot->shown = want;
    if (want) {
        service->adopt_focus_context();
        toolbar_sync(service);
        tray_show(service);
    } else {
        hide_ui(service);
    }
}

// The UI store is keyed by an opaque handle. A TextService is one per thread
// and alive for the whole activation, exactly like an IMM32 HIMC: it is the
// thread-level UI handle.
rpimm::InputContext ui_handle(TextService* service) {
    return reinterpret_cast<rpimm::InputContext>(service);
}

Session* active_session(TextService* service) {
    if (service == nullptr) return nullptr;
    ITfContext* context = service->active_context();
    if (context == nullptr) return nullptr;
    return imfw::tsf::acquire_session(context, service->client_id());
}

void bridge_state(void* user, bool* open, bool* fullwidth,
                  bool* english_punctuation, bool* full_glyph,
                  bool* sentence_enabled) {
    auto* service = static_cast<TextService*>(user);
    Session* session = active_session(service);
    if (session != nullptr) {
        *open = session->host.is_open();
        *fullwidth = session->state.fullwidth;
        *english_punctuation = !session->state.punct_fullwidth;
        *full_glyph = session->state.full_glyph;
        *sentence_enabled = session->state.sentence_enabled;
        return;
    }
    // Activate happens before the first key: show the same defaults a fresh
    // session gets from apply_settings_to_session().
    const imfw::Scheme& scheme = imfw::scheme_instance();
    *open = true;
    *fullwidth = false;
    *english_punctuation = scheme.settings().force_english_punctuation;
    *full_glyph = false;
    *sentence_enabled = scheme.settings().sentence_enabled;
}

bool bridge_action(void* user, int action) {
    auto* service = static_cast<TextService*>(user);
    Session* session = active_session(service);
    switch (static_cast<imfw::ui::ToolbarAction>(action)) {
    case imfw::ui::ToolbarAction::ToggleOpen:
        if (session != nullptr)
            session->host.set_open(!session->host.is_open());
        return true;
    case imfw::ui::ToolbarAction::ToggleWidth:
        if (session != nullptr)
            session->state.fullwidth = !session->state.fullwidth;
        return true;
    case imfw::ui::ToolbarAction::TogglePunctuation: {
        const bool english = imfw::scheme_instance().toggle_punctuation_mode();
        if (session != nullptr) session->state.punct_fullwidth = !english;
        return true;
    }
    case imfw::ui::ToolbarAction::ToggleGlyph:
        // TsfHost flips state.full_glyph; the repaint follows via the caller's
        // update_toolbar_buttons() in on_toolbar_action().
        if (session != nullptr) session->host.toggle_glyph_mode();
        return true;
    case imfw::ui::ToolbarAction::ToggleSentence:
        if (session != nullptr) {
            session->host.toggle_sentence_mode();
            session->state.sentence_enabled =
                imfw::scheme_instance().sentence_enabled();
            if (session->state.engine != nullptr)
                session->state.engine->set_sentence_enabled(
                    session->state.sentence_enabled);
        }
        return true;
    default:
        // OpenSettings and ToggleKeyboard stay with the UI layer.
        return false;
    }
}

void bridge_reload(void*) { imfw::tsf::reload_sessions(); }

}  // namespace

void TextService::set_active_context(ITfContext* pic) {
    // Keys and focus hand-offs only reach the TIP thread that owns the input:
    // record that this thread is the live one even when GetFocus() is late.
    if (pic != nullptr) m_tsf_foreground = true;
    if (pic == m_active_ctx) return;
    if (m_active_ctx != nullptr) m_active_ctx->Release();
    m_active_ctx = pic;
    if (m_active_ctx != nullptr) m_active_ctx->AddRef();
}

void TextService::adopt_focus_context() {
    if (m_thread_mgr == nullptr) return;
    ITfDocumentMgr* doc = nullptr;
    if (FAILED(m_thread_mgr->GetFocus(&doc)) || doc == nullptr) return;
    ITfContext* top = nullptr;
    if (SUCCEEDED(doc->GetTop(&top)) && top != nullptr) {
        set_active_context(top);
        top->Release();
    }
    doc->Release();
}

bool TextService::has_focus_document() const {
    if (m_thread_mgr == nullptr) return false;
    ITfDocumentMgr* doc = nullptr;
    if (FAILED(m_thread_mgr->GetFocus(&doc)) || doc == nullptr) return false;
    ITfContext* top = nullptr;
    const bool editable = SUCCEEDED(doc->GetTop(&top)) && top != nullptr;
    if (top != nullptr) top->Release();
    doc->Release();
    return editable;
}

void toolbar_activate(TextService* service) {
    if (service == nullptr) return;
    const imfw::UiToolbarBridge bridge{service, &bridge_state, &bridge_action,
                                       &bridge_reload};
    imfw::UiToolbarSetBridge(ui_handle(service), bridge);
    if (slot_for(service) == nullptr)
        g_focus_slots.push_back(FocusSlot{service, false});
    // The watchdog must run even while every host is non-foreground: that is
    // the only way a lost OnSetFocus(FALSE) can ever be recovered.
    tray_watchdog_start();
    toolbar_reconcile(service);
}

void toolbar_deactivate(TextService* service) {
    if (service == nullptr) return;
    hide_ui(service);
    for (std::size_t i = 0; i < g_focus_slots.size(); ++i) {
        if (g_focus_slots[i].service == service) {
            g_focus_slots.erase(g_focus_slots.begin() + static_cast<std::ptrdiff_t>(i));
            break;
        }
    }
    if (g_focus_slots.empty()) tray_watchdog_stop();
    imfw::UiToolbarClearBridge(ui_handle(service));
    imfw::UiDestroy(ui_handle(service));  // frees the per-thread UI context
}

void toolbar_set_focus(TextService* service, bool foreground) {
    if (service == nullptr || service->client_id() == 0) return;
    FocusSlot* slot = slot_for(service);
    if (slot == nullptr) return;
    if (!foreground) {
        // TSF says this TIP lost focus: hide immediately instead of waiting
        // for the next tick. The watchdog keeps polling in case TSF is wrong.
        if (slot->shown) {
            slot->shown = false;
            hide_ui(service);
        }
        return;
    }
    toolbar_reconcile(service);
}

void toolbar_watchdog_tick() {
    for (std::size_t i = 0; i < g_focus_slots.size(); ++i)
        toolbar_reconcile(g_focus_slots[i].service);
}

void toolbar_sync(TextService* service) {
    if (service == nullptr) return;
    // A key may arrive while another host owns the foreground; never let a
    // state repaint resurrect a toolbar/tray icon the watchman just hid.
    FocusSlot* slot = slot_for(service);
    if (slot != nullptr && !slot->shown) return;
    Session* session = active_session(service);
    if (session != nullptr) {
        imfw::UiToolbarShow(ui_handle(service), session->host.is_open(),
                            session->state.full_glyph);
    } else {
        imfw::UiToolbarShow(ui_handle(service), true, false);
    }
}

}  // namespace rospinyin::tip
