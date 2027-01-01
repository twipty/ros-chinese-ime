// RosPinyin TIP - ITfKeyEventSink (T1)
// SPDX-License-Identifier: MIT
//
// TSF gives us the same WPARAM/LPARAM pair as IMM32, so the native translation
// and the entire imfw key policy are reused unchanged. What is new here is the
// hand-off to TSF: committed text goes through an ITfEditSession, while the
// composition/candidate view is painted by the shared Win32 UI layer anchored
// at ITfContextView::GetTextExt.

#include "tip_internal.hpp"

#include "tsf_key_map.hpp"
#include "tsf_session.hpp"

#include <imfw/host.hpp>
#include <imfw/utf8.hpp>

#include <cstring>
#include <new>
#include <string>

namespace rospinyin::tip {
namespace {

void set_eaten(WINBOOL* pfEaten, WINBOOL value) {
    if (pfEaten) *pfEaten = value;
}

imfw::KeyEvent key_event(WPARAM wParam, LPARAM lParam) {
    BYTE keys[256] = {};
    GetKeyboardState(keys);
    return imfw::tsf::key_event_from(static_cast<UINT>(wParam),
                                     static_cast<unsigned long>(lParam), keys);
}

std::wstring u32_to_wide(const std::u32string& text) {
    std::wstring out;
    for (char32_t cp : text) {
        const std::string utf8 = imfw::u32_to_utf8(cp);
        if (utf8.empty()) continue;  // invalid scalar: never emit malformed UTF-8
        out.append(imfw::utf8_to_wide(utf8));
    }
    return out;
}

// Read-only edit session: ask TSF where the insertion point is. Nothing here
// is fatal -- when GetTextExt is unavailable the Host falls back to the caret,
// which the Win32 UI layer has always used.
class AnchorEditSession : public ITfEditSession {
public:
    AnchorEditSession(ITfContext* context, imfw::tsf::TsfHost* host)
        : m_context(context), m_host(host) {
        if (m_context) m_context->AddRef();
    }

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override {
        if (!ppv) return E_POINTER;
        *ppv = nullptr;
        if (same_guid(riid, kIidIUnknown) ||
            same_guid(riid, kIidITfEditSession)) {
            *ppv = static_cast<ITfEditSession*>(this);
            AddRef();
            return S_OK;
        }
        return E_NOINTERFACE;
    }

    ULONG STDMETHODCALLTYPE AddRef() override {
        return static_cast<ULONG>(++m_ref);
    }

    ULONG STDMETHODCALLTYPE Release() override {
        const long left = --m_ref;
        if (left == 0) delete this;
        return static_cast<ULONG>(left < 0 ? 0 : left);
    }

    HRESULT STDMETHODCALLTYPE DoEditSession(TfEditCookie ec) override {
        if (!m_context || !m_host) return E_INVALIDARG;

        ITfInsertAtSelection* insert = nullptr;
        if (FAILED(m_context->QueryInterface(
                kIidITfInsertAtSelection, reinterpret_cast<void**>(&insert)))) {
            return S_OK;
        }

        ITfRange* range = nullptr;
        const HRESULT hr = insert->InsertTextAtSelection(
            ec, TF_IAS_QUERYONLY, L"", 0, &range);
        if (SUCCEEDED(hr) && range != nullptr) {
            ITfContextView* view = nullptr;
            if (SUCCEEDED(m_context->QueryInterface(
                    IID_ITfContextView, reinterpret_cast<void**>(&view))) &&
                view != nullptr) {
                RECT rect{};
                BOOL clipped = FALSE;
                if (SUCCEEDED(view->GetTextExt(ec, range, &rect, &clipped))) {
                    POINT anchor{rect.left, rect.bottom};
                    m_host->set_anchor(anchor);
                }
                view->Release();
            }
            range->Release();
        }
        insert->Release();
        return S_OK;
    }

private:
    ~AnchorEditSession() {
        if (m_context) m_context->Release();
    }

    long m_ref{1};
    ITfContext* m_context{nullptr};
    imfw::tsf::TsfHost* m_host{nullptr};
};

}  // namespace

HRESULT STDMETHODCALLTYPE TextService::OnSetFocus(WINBOOL fForeground) {
    // TSF calls this when focus enters or leaves the thread although the TIP
    // stays active: hide the thread-level toolbar and tray icon while another
    // application is in front, mirroring ImeSetActiveContext(FALSE).
    const bool foreground = fForeground != FALSE;
    set_tsf_foreground(foreground);
    // A TIP that lost focus must not keep an old context around: another text
    // service thread in this process (Win11 Notepad has several) could
    // otherwise satisfy has_input_focus() with a stale document.
    if (!foreground) set_active_context(nullptr);
    toolbar_set_focus(this, foreground);
    return S_OK;
}

HRESULT STDMETHODCALLTYPE TextService::OnTestKeyDown(
    ITfContext* pic, WPARAM wParam, LPARAM lParam, WINBOOL* pfEaten) {
    if (pic == nullptr) {
        set_eaten(pfEaten, FALSE);
        return S_OK;
    }
    set_active_context(pic);
    imfw::tsf::Session* session = imfw::tsf::acquire_session(pic, m_tid);
    const imfw::KeyEvent event = key_event(wParam, lParam);
    // wants_key() owns the Shift latch and hotkey flips, so it runs here once
    // and its decision is consumed by OnKeyDown.
    const bool claimed = imfw::wants_key(session->state, event, session->host);
    session->test_valid = true;
    session->test_claimed = claimed;
    set_eaten(pfEaten, claimed ? TRUE : FALSE);
    toolbar_sync(this);  // Shift / Ctrl+Alt+G/S/Space changed the state (DEF-034, P4)
    return S_OK;
}

HRESULT STDMETHODCALLTYPE TextService::OnTestKeyUp(
    ITfContext* pic, WPARAM wParam, LPARAM lParam, WINBOOL* pfEaten) {
    // Lone-Shift toggling happens on key-UP inside wants_key(); it never claims
    // the key, so TSF must still let it reach the application.
    if (pic != nullptr) {
        set_active_context(pic);
        imfw::tsf::Session* session = imfw::tsf::acquire_session(pic, m_tid);
        const imfw::KeyEvent event = key_event(wParam, lParam);
        imfw::wants_key(session->state, event, session->host);
        toolbar_sync(this);
    }
    set_eaten(pfEaten, FALSE);
    return S_OK;
}

HRESULT STDMETHODCALLTYPE TextService::OnKeyDown(
    ITfContext* pic, WPARAM wParam, LPARAM lParam, WINBOOL* pfEaten) {
    if (pic == nullptr) {
        set_eaten(pfEaten, FALSE);
        return S_OK;
    }
    set_active_context(pic);

    imfw::tsf::Session* session = imfw::tsf::acquire_session(pic, m_tid);
    const imfw::KeyEvent event = key_event(wParam, lParam);
    const bool claimed = session->test_valid
                             ? session->test_claimed
                             : imfw::wants_key(session->state, event,
                                               session->host);
    session->test_valid = false;
    if (!claimed) {
        set_eaten(pfEaten, FALSE);
        toolbar_sync(this);
        return S_OK;
    }

    // Capture the caret once per composition. A stale rectangle from a
    // previous commit must never drag the popups to the old location.
    session->host.clear_anchor();
    AnchorEditSession* anchor =
        new (std::nothrow) AnchorEditSession(pic, &session->host);
    if (anchor != nullptr) {
        pic->RequestEditSession(m_tid, anchor, TF_ES_SYNC | TF_ES_READ, nullptr);
        anchor->Release();
    }

    const imfw::KeyResult result =
        imfw::handle_key(session->state, event, session->host);
    HRESULT hr = S_OK;
    if (!result.commit.empty()) {
        FixedCharEditSession* commit = new (std::nothrow)
            FixedCharEditSession(pic, u32_to_wide(result.commit));
        if (commit == nullptr) return E_OUTOFMEMORY;
        HRESULT session_hr = S_OK;
        hr = pic->RequestEditSession(m_tid, commit,
                                     TF_ES_SYNC | TF_ES_READWRITE, &session_hr);
        commit->Release();
        if (SUCCEEDED(hr)) hr = session_hr;
    }

    set_eaten(pfEaten, TRUE);
    toolbar_sync(this);  // width/space/punctuation may have flipped mid-key
    return hr;
}

HRESULT STDMETHODCALLTYPE TextService::OnKeyUp(
    ITfContext* /*pic*/, WPARAM /*wParam*/, LPARAM /*lParam*/,
    WINBOOL* pfEaten) {
    set_eaten(pfEaten, FALSE);
    return S_OK;
}

HRESULT STDMETHODCALLTYPE TextService::OnPreservedKey(
    ITfContext* /*pic*/, REFGUID /*rguid*/, WINBOOL* pfEaten) {
    set_eaten(pfEaten, FALSE);
    return S_OK;
}

}  // namespace rospinyin::tip
