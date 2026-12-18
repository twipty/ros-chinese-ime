// imfw — reusable IMM32 input-method framework for ReactOS
// SPDX-License-Identifier: MIT
//
// Implementation of the ime_ui.h bridge. Per-HIMC windows are created lazily
// on the first UiShow call (i.e. from an IMM32 key entry point), never from
// DllMain. Window state is destroyed when the IME is deselected. All window
// classes and the toolbar label come from the Scheme, so this file serves
// every assembled IME unchanged.

#include "ime_ui.h"
#include "ime_host.h"

#include "candidate_window.h"
#include "composition_window.h"
#include "session_store.hpp"
#include "soft_keyboard.h"
#include "toolbar.h"
#include "toolbar_window.h"
#include "ui_window.h"
#include "ui_session_context.hpp"
#include "win32_host.h"

#include <windows.h>
#include <imm.h>

#include <imfw/emit_text.hpp>
#include <imfw/scheme.hpp>
#include "toolbar_state.hpp"

#include <map>
#include <memory>
#include <string>
#include <vector>

namespace imfw {
namespace {

// 0 = the assembled Scheme has no brand colour (the framework default is
// neutral on purpose). The Win32 painter owns its own fallback; a brand
// colour is a Scheme property and must never be assumed by the core.
std::uint32_t ui_accent(std::uint32_t rgb) noexcept {
    return rgb != 0 ? rgb : 0x00808080;  // neutral grey, not a brand colour
}

// The soft keyboard's grid is shared, but its WINDOW CLASS is not: two IME
// DLLs in one process must register different names or the second one uses
// the first one's WndProc. The name belongs to the assembled Scheme; a
// scheme without a soft keyboard simply declines to open one.
const wchar_t* soft_key_class() {
    const wchar_t* name = scheme_instance().soft_keyboard_class();
    return (name != nullptr && name[0] != L'\0') ? name : nullptr;
}

// Same locking rationale as host/session_store.cpp: CRITICAL_SECTION keeps
// libwinpthread out of the IME PE on MinGW.
class UiStore {
public:
    UiStore() { InitializeCriticalSection(&cs_); }
    ~UiStore() { DeleteCriticalSection(&cs_); }

    ui::UiSessionContext* find(rpimm::InputContext hIMC) {
        if (hIMC == nullptr) return nullptr;
        EnterCriticalSection(&cs_);
        ui::UiSessionContext* result = nullptr;
        const auto it = contexts_.find(hIMC);
        if (it != contexts_.end()) result = it->second.get();
        LeaveCriticalSection(&cs_);
        return result;
    }

    ui::UiSessionContext* get(rpimm::InputContext hIMC) {
        if (hIMC == nullptr) return nullptr;
        EnterCriticalSection(&cs_);
        auto& slot = contexts_[hIMC];
        if (!slot) {
            slot = std::make_unique<ui::UiSessionContext>();
            ui::bind_ui_runtime(*slot);
        }
        ui::UiSessionContext* result = slot.get();
        LeaveCriticalSection(&cs_);
        return result;
    }

    void erase(rpimm::InputContext hIMC) {
        if (hIMC == nullptr) return;
        EnterCriticalSection(&cs_);
        contexts_.erase(hIMC);
        LeaveCriticalSection(&cs_);
    }

private:
    CRITICAL_SECTION cs_;
    std::map<rpimm::InputContext, std::unique_ptr<ui::UiSessionContext>> contexts_;
};

UiStore& store() {
    static UiStore instance;  // constructed on first use, never in DllMain
    return instance;
}

// M6/P9: the toolbar reports an intent, never performs a state change. All
// four toggles go through the same Win32Host/key-policy path as their keyboard
// shortcuts, so clicking and pressing Ctrl+Shift+X cannot diverge.
void update_toolbar_buttons(ui::UiSessionContext& ctx) {
    const Scheme& scheme = scheme_instance();
    const Scheme::UiCapabilities caps = scheme.ui_capabilities();
    if (ctx.toolbar_bridge.state != nullptr) {
        // Non-IMM32 frontend (TSF TIP): the bridge owns the five session
        // toggles; everything else is still the UI layer's own state.
        ToolbarState icons;
        bool open = true, fullwidth = false, english_punctuation = false;
        bool full_glyph = false, sentence_enabled = true;
        ctx.toolbar_bridge.state(ctx.toolbar_bridge.user, &open, &fullwidth,
                                 &english_punctuation, &full_glyph,
                                 &sentence_enabled);
        icons.open = open;
        icons.fullwidth = fullwidth;
        icons.english_punctuation = english_punctuation;
        icons.full_glyph = full_glyph;
        icons.sentence_enabled = sentence_enabled;
        icons.sentence_available = caps.sentence;
        icons.keyboard_visible = ctx.keyboard.visible();
        icons.accent_rgb = ui_accent(scheme.accent_rgb());
        ctx.toolbar.set_state(icons);
        return;
    }
    ImeSessionState* state =
        ctx.himc != nullptr ? acquire_session(ctx.himc) : nullptr;
    bool open = true;
    if (ctx.himc != nullptr) {
        win32::Win32Host host(ctx.himc);
        open = host.is_open();
    }
    const ToolbarState icons{
        open,
        // 2026-12-01 brand default: halfwidth until a session says otherwise.
        state != nullptr ? state->fullwidth : false,
        // R11: punctuation language is independent of character width. The
        // session gate is the live value; fall back to the persisted setting
        // before a session exists (e.g. toolbar shown before IME select).
        state != nullptr ? !state->punct_fullwidth
                         : scheme.settings().force_english_punctuation,
        state != nullptr && state->full_glyph,
        state != nullptr ? state->sentence_enabled
                         : scheme.settings().sentence_enabled,
        caps.sentence,  // capability hides the button; state only paints it
        ctx.keyboard.visible(),
        ui_accent(scheme.accent_rgb()),
    };
    ctx.toolbar.set_state(icons);
}

void on_toolbar_action(ui::ToolbarAction action, void* context) {
    ui::UiSessionContext* ctx = static_cast<ui::UiSessionContext*>(context);
    if (ctx == nullptr) return;
    // A frontend bridge gets first refusal on every click; the actions it
    // declines (Settings, soft keyboard) fall through to the UI layer below.
    if (ctx->toolbar_bridge.action != nullptr &&
        ctx->toolbar_bridge.action(ctx->toolbar_bridge.user,
                                   static_cast<int>(action))) {
        update_toolbar_buttons(*ctx);
        return;
    }
    if (ctx->himc == nullptr) return;
    win32::Win32Host host(ctx->himc);
    ImeSessionState* state = acquire_session(ctx->himc);

    switch (action) {
    case ui::ToolbarAction::ToggleOpen:
        host.set_open(!host.is_open());
        UiToolbarSetOpen(ctx->himc, host.is_open());
        break;
    case ui::ToolbarAction::ToggleWidth:
        // S2 R3: the Width icon changes CHARACTER WIDTH only; the punctuation
        // language gate is a separate control. 2026-12-02: width is a
        // per-session state, not a persisted setting -- a new session always
        // starts halfwidth and only this click (or Ctrl+Shift+Space) flips it.
        if (state != nullptr) state->fullwidth = !state->fullwidth;
        break;
    case ui::ToolbarAction::TogglePunctuation: {
        // R11: the scheme owns and persists the language choice; the live
        // session gate is updated in place so the next keystroke already
        // produces the new glyph. Character width is NOT touched.
        const bool english = scheme_instance().toggle_punctuation_mode();
        if (state != nullptr) state->punct_fullwidth = !english;
        break;
    }
    case ui::ToolbarAction::ToggleGlyph:
        host.toggle_glyph_mode();  // refreshes the caption itself
        break;
    case ui::ToolbarAction::ToggleSentence:
        host.toggle_sentence_mode();  // the scheme persists the new value
        if (state != nullptr) {
            state->sentence_enabled = scheme_instance().sentence_enabled();
            if (state->engine != nullptr) {
                state->engine->set_sentence_enabled(state->sentence_enabled);
            }
        }
        break;
    case ui::ToolbarAction::OpenSettings:
        if (scheme_instance().configure(ctx->toolbar.handle())) {
            reload_sessions();
            if (ctx->toolbar_bridge.reload != nullptr)
                ctx->toolbar_bridge.reload(ctx->toolbar_bridge.user);
        }
        break;
    case ui::ToolbarAction::ToggleKeyboard:
        if (ctx->keyboard.visible()) {
            ctx->keyboard.dismiss();
        } else {
            const wchar_t* class_name = soft_key_class();
            if (class_name == nullptr) break;
            // The glyph grid is shared; the accent and the window class come
            // from the assembled Scheme.
            const std::uint32_t rgb = ui_accent(scheme_instance().accent_rgb());
            ctx->keyboard.set_accent(RGB((rgb >> 16) & 0xFF,
                                         (rgb >> 8) & 0xFF, rgb & 0xFF));
            ctx->keyboard.show(g_hInst, class_name);
        }
        break;
    default:
        break;
    }
    update_toolbar_buttons(*ctx);
}

// R15: right-clicking the keyboard icon picks a soft-key category directly,
// as in Windows/Sogou. A closed keyboard is opened on the chosen page; an
// open one just switches pages. Left-click still toggles visibility.
void on_toolbar_select_page(int page_index, void* context) {
    ui::UiSessionContext* ctx = static_cast<ui::UiSessionContext*>(context);
    if (ctx == nullptr || page_index < 0 ||
        page_index >= kSoftKeyPageCount) {
        return;
    }
    const wchar_t* class_name = soft_key_class();
    if (class_name == nullptr) return;
    const std::uint32_t rgb = ui_accent(scheme_instance().accent_rgb());
    ctx->keyboard.set_accent(RGB((rgb >> 16) & 0xFF, (rgb >> 8) & 0xFF,
                                 rgb & 0xFF));
    if (!ctx->keyboard.visible()) {
        ctx->keyboard.show(g_hInst, class_name);
    }
    ctx->keyboard.select_page(page_index);
    update_toolbar_buttons(*ctx);
}

// Focus resolution shared by the soft keyboard click path and the caret anchor.
// The soft keyboard is WS_EX_NOACTIVATE; GetFocus() on the IME thread can be
// NULL (or name an IME-owned window) when the click comes from the floating
// tool window, so ask the foreground thread for its focus first and fall back
// to GetFocus(). (2026-12-06 soft-keyboard fix, reused by DEF-030.)
HWND focused_window() {
    GUITHREADINFO info{};
    info.cbSize = sizeof(info);
    if (GetGUIThreadInfo(0, &info) != FALSE && info.hwndFocus != nullptr)
        return info.hwndFocus;
    return GetFocus();
}

// A soft-key symbol bypasses the engine/composition entirely: it is already
// finished text. Reuse the host-tested UTF-32 -> UTF-16 conversion so a
// non-BMP symbol still arrives as a well-formed surrogate pair, then send the
// same WM_IME_CHAR messages ImeToAsciiEx would have returned.
void emit_soft_key(void* context, const std::u32string& text) {
    (void)context;
    // 2026-12-06: the soft keyboard is WS_EX_NOACTIVATE. GetFocus() on the
    // IME thread can be NULL (or name an IME-owned window) when the click
    // comes from the floating tool window, so ask the FOREGROUND thread for
    // its focus instead. Fall back to GetFocus() only if that fails.
    const HWND focus = focused_window();
    if (focus == nullptr) return;
    const std::u16string units = to_utf16_units(text);
    // A soft-key click is finished text, not a composition: send the plain
    // WM_CHAR the edit control already handles for typed characters. Going
    // through WM_IME_CHAR here was silently dropped by ReactOS's EDIT while
    // a physical key (which IMM32 turns into VK_PROCESSKEY first) worked.
    for (const char16_t unit : units) {
        SendMessageW(focus, WM_CHAR, static_cast<WPARAM>(unit), 1);
    }
}

// R13: closing via the native caption X bypasses the toolbar action handler,
// so refresh the keyboard icon from a visibility callback instead.
void on_keyboard_visibility(void* context) {
    ui::UiSessionContext* ctx = static_cast<ui::UiSessionContext*>(context);
    if (ctx != nullptr) update_toolbar_buttons(*ctx);
}

POINT caret_anchor(ui::UiSessionContext& ctx) {
    POINT pt{};
    const HWND focus = focused_window();
    if (focus != nullptr) {
        // DEF-030, leg B: ask the focused window where the caret cell really
        // is before trusting GetCaretPos(). Firefox (and other self-drawn text
        // hosts) has no Win32 caret and instead answers this request with
        // IMECHARPOSITION.pt in screen coordinates. dwCharPos stays 0 because
        // we never publish GCS_COMPSTR. A 50 ms timeout with ABORTIFHUNG keeps
        // a hung application from blocking the key path; any failure falls
        // through to the existing caret/mouse behaviour unchanged.
        IMECHARPOSITION icp{};
        icp.dwSize = sizeof(IMECHARPOSITION);
        icp.dwCharPos = 0;
        DWORD_PTR answer = 0;
        if (SendMessageTimeoutW(focus, WM_IME_REQUEST, IMR_QUERYCHARPOSITION,
                                reinterpret_cast<LPARAM>(&icp),
                                SMTO_ABORTIFHUNG | SMTO_BLOCK, 50,
                                &answer) != 0 &&
            answer != 0) {
            ctx.feedback->anchor_from_caret = 3;
            return icp.pt;
        }
        if (GetCaretPos(&pt)) {
            ClientToScreen(focus, &pt);
            ctx.feedback->anchor_from_caret = 1;
            return pt;
        }
    }
    // No focus or no caret: fall back to the mouse. Recorded because this is
    // the only way the popup can end up somewhere unrelated to the input
    // field, and a trace that cannot tell the two apart is useless when the
    // user reports "the box jumped".
    ctx.feedback->anchor_from_caret = 0;
    pt.x = 0;
    pt.y = 0;
    GetCursorPos(&pt);
    return pt;
}

// How much room the popup group needs at most. Used to clamp the anchor so it
// never has to be recomputed later: a clamp that reads the window's *measured*
// width moves the box every time the text grows a letter.
constexpr int kPopupRightMargin = 300;
constexpr int kPopupBottomMargin = 260;

// Every window is placed AND sized here, in one SetWindowPos per window per
// call, and only when the geometry actually changed (see
// UiWindow::apply_geometry). The composition window measures its own text in
// update() but no longer calls SetWindowPos itself: two owners of the same
// window geometry is how "zhongguo" ended up clipped to the width of "zhong".
//
// The anchor comes from the context, not from the live caret, and x is
// computed from the anchor alone -- deliberately no measured width in the
// formula. Typing another letter or flipping a page must not move a window the
// user is currently reading.
void place_windows(ui::UiSessionContext& ctx, const POINT& anchor) {
    const int screen_w = GetSystemMetrics(SM_CXSCREEN);
    const int screen_h = GetSystemMetrics(SM_CYSCREEN);

    int x = anchor.x + 12;
    if (screen_w > 0 && x > screen_w - kPopupRightMargin) {
        x = screen_w - kPopupRightMargin;
    }
    if (x < 0) x = 0;

    int comp_y = anchor.y + 20;
    int cand_y = comp_y + ctx.composition.height();
    if (ctx.flip) {
        const int bottom = anchor.y - 4;
        cand_y = bottom - ctx.candidates.height();
        comp_y = cand_y - ctx.composition.height();
        if (comp_y < 0) comp_y = 0;
    }
    ctx.composition.apply_geometry(x, comp_y, ctx.composition.width(),
                                   ctx.composition.height());
    ctx.candidates.apply_geometry(x, cand_y, ctx.candidates.width(),
                                  ctx.candidates.height());

    ui::ui_record_popup_geometry(ctx, x, comp_y, cand_y, anchor);
}

}  // namespace

void show_impl(rpimm::InputContext hIMC, const wchar_t* composition_text,
               const std::vector<std::string>& segments,
               const CandidatePager& pager, bool full_glyph,
               const POINT* caller_anchor) {
    ui::UiSessionContext* ctx = store().get(hIMC);
    if (ctx == nullptr) return;

    const Scheme& scheme = scheme_instance();
    ctx->composition.update(g_hInst, scheme.composition_class(),
                            composition_text, segments, full_glyph);
    ctx->candidates.update(g_hInst, scheme.candidate_class(), pager,
                           full_glyph, scheme.settings());

    if (!ctx->composition.visible() && !ctx->candidates.visible()) return;
    // Anchor once per composition. Re-reading the caret on every key was the
    // other half of "the box drifts while I type": the caret moves with every
    // committed character, and the IME's own popup followed it.
    if (!ctx->anchored) {
        const POINT anchor =
            caller_anchor != nullptr ? *caller_anchor : caret_anchor(*ctx);
        const int screen_h = GetSystemMetrics(SM_CYSCREEN);
        ctx->anchor = anchor;
        ctx->flip = screen_h > 0 && anchor.y + kPopupBottomMargin > screen_h;
        ctx->anchored = true;
        if (caller_anchor != nullptr) ctx->feedback->anchor_from_caret = 2;
    }
    place_windows(*ctx, ctx->anchor);
}

void UiShow(rpimm::InputContext hIMC, const wchar_t* composition_text,
            const std::vector<std::string>& segments,
            const CandidatePager& pager, bool full_glyph) {
    show_impl(hIMC, composition_text, segments, pager, full_glyph, nullptr);
}

void UiShowAt(rpimm::InputContext hIMC, const wchar_t* composition_text,
              const std::vector<std::string>& segments,
              const CandidatePager& pager, bool full_glyph,
              const POINT& anchor) {
    show_impl(hIMC, composition_text, segments, pager, full_glyph, &anchor);
}

void UiHide(rpimm::InputContext hIMC) {
    ui::UiSessionContext* ctx = store().find(hIMC);
    if (ctx == nullptr) return;
    ctx->composition.hide();
    ctx->candidates.hide();
    // Next composition starts wherever the caret is *then*.
    ctx->anchored = false;
}

void UiDestroy(rpimm::InputContext hIMC) {
    store().erase(hIMC);
}

void UiToolbarShow(rpimm::InputContext hIMC, bool ime_open, bool full_glyph) {
    ui::UiSessionContext* ctx = store().get(hIMC);
    if (ctx == nullptr) return;
    ctx->himc = hIMC;

    const Scheme& scheme = scheme_instance();
    ctx->toolbar_open = ime_open;
    ctx->toolbar_full = full_glyph;
    ctx->toolbar_shown = true;

    // Installed on every show: the context can be reused after a focus change,
    // and the handler must always point at the CURRENT context object.
    ctx->toolbar.set_handler(&on_toolbar_action, ctx);
    ctx->toolbar.set_page_handler(&on_toolbar_select_page, ctx);
    ctx->keyboard.set_emit_handler(&emit_soft_key, ctx);
    ctx->keyboard.set_visibility_handler(&on_keyboard_visibility, ctx);
    update_toolbar_buttons(*ctx);

    // No text caption: the icon buttons ARE the status indicator (S2 rework).
    ctx->toolbar.update(g_hInst, scheme.toolbar_class(), L"");
}

void UiToolbarRefresh(rpimm::InputContext hIMC, bool full_glyph) {
    ui::UiSessionContext* ctx = store().find(hIMC);
    if (ctx == nullptr || !ctx->toolbar_shown) return;
    if (ctx->toolbar_full == full_glyph) return;
    UiToolbarShow(hIMC, ctx->toolbar_open, full_glyph);
}

void UiToolbarSetOpen(rpimm::InputContext hIMC, bool ime_open) {
    ui::UiSessionContext* ctx = store().find(hIMC);
    if (ctx == nullptr || !ctx->toolbar_shown) return;
    if (ctx->toolbar_open == ime_open) return;
    UiToolbarShow(hIMC, ime_open, ctx->toolbar_full);
}

void UiToolbarHide(rpimm::InputContext hIMC) {
    ui::UiSessionContext* ctx = store().find(hIMC);
    if (ctx == nullptr) return;
    ctx->toolbar.hide();
    ctx->toolbar_shown = false;
    ctx->keyboard.dismiss();  // no IME, no floating symbol window/menu
}

void UiToolbarSetBridge(rpimm::InputContext hIMC, const UiToolbarBridge& bridge) {
    ui::UiSessionContext* ctx = store().get(hIMC);
    if (ctx == nullptr) return;
    ctx->toolbar_bridge = bridge;
}

void UiToolbarClearBridge(rpimm::InputContext hIMC) {
    ui::UiSessionContext* ctx = store().find(hIMC);
    if (ctx == nullptr) return;
    ctx->toolbar_bridge = UiToolbarBridge{nullptr, nullptr, nullptr, nullptr};
}

bool UiSoftKeySymbol(rpimm::InputContext hIMC, UINT vk,
                     std::u32string* out) {
    ui::UiSessionContext* ctx = store().find(hIMC);
    if (ctx == nullptr || !ctx->keyboard.visible()) return false;
    return ctx->keyboard.symbol_for_vk(vk, out);
}

void UiSoftKeyPress(rpimm::InputContext hIMC, UINT vk, bool down) {
    // find(), not get(): a key press must never CREATE a session context (or a
    // window) just because no toolbar was ever shown for this HIMC.
    ui::UiSessionContext* ctx = store().find(hIMC);
    if (ctx == nullptr) return;
    ctx->keyboard.note_physical_key(vk, down);
}

namespace ui {

UiFeedback& default_ui_feedback() {
    // The process default: what the context-free accessors read. A session that
    // owns its own UiFeedback stops writing here, which is the point of X3-b;
    // the single-IME product never does, so its readings stay identical.
    static UiFeedback instance;
    return instance;
}

void bind_ui_runtime(UiSessionContext& ctx) {
    ctx.composition.bind_runtime(ctx.runtime);
    ctx.candidates.bind_runtime(ctx.runtime);
    ctx.toolbar.bind_runtime(ctx.runtime);
    ctx.keyboard.bind_runtime(ctx.runtime);
}

void ui_record_popup_geometry(UiSessionContext& ctx, int x, int comp_y,
                              int cand_y, const POINT& anchor) {
    UiFeedback& fb = *ctx.feedback;
    fb.last_geometry.comp_x = x;
    fb.last_geometry.comp_y = comp_y;
    fb.last_geometry.comp_w = ctx.composition.width();
    fb.last_geometry.comp_h = ctx.composition.height();
    fb.last_geometry.cand_x = x;
    fb.last_geometry.cand_y = cand_y;
    fb.last_geometry.cand_w = ctx.candidates.width();
    fb.last_geometry.cand_h = ctx.candidates.height();
    fb.last_geometry.anchor_x = anchor.x;
    fb.last_geometry.anchor_y = anchor.y;
    // The anchor fields are screen coordinates (int) on purpose: no pointer or
    // handle is ever narrowed or stored here (x64 discipline, X3-b).
    fb.last_geometry.anchor_from_caret = fb.anchor_from_caret;
}

}  // namespace ui

UiCounters UiCountersSnapshot() {
    const ui::UiStats s = ui::ui_stats();
    return UiCounters{s.place_calls, s.place_changes, s.show_real,
                      s.invalidates};
}

UiGeometry UiLastGeometry() { return ui::default_ui_feedback().last_geometry; }

}  // namespace imfw
