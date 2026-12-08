// RosPinyin TIP - ITfKeyEventSink (T0)
// SPDX-License-Identifier: MIT
//
// One fixed trigger key ('A') is eaten and turned into a fixed character.
// No engine, no composition, no candidate window: those belong to T1.

#include "tip_internal.hpp"

#include <new>

namespace rospinyin::tip {
namespace {

// T0 probe: VK_A. Kept as a named constant so the guest steps can state the
// exact key without referring to an implementation detail.
constexpr WPARAM kProbeKey = 'A';

void set_eaten(WINBOOL* pfEaten, WINBOOL value) {
    if (pfEaten) *pfEaten = value;
}

}  // namespace

HRESULT STDMETHODCALLTYPE TextService::OnSetFocus(WINBOOL /*fForeground*/) {
    return S_OK;
}

HRESULT STDMETHODCALLTYPE TextService::OnTestKeyDown(
    ITfContext* /*pic*/, WPARAM wParam, LPARAM /*lParam*/, WINBOOL* pfEaten) {
    set_eaten(pfEaten, wParam == kProbeKey ? TRUE : FALSE);
    return S_OK;
}

HRESULT STDMETHODCALLTYPE TextService::OnTestKeyUp(
    ITfContext* /*pic*/, WPARAM /*wParam*/, LPARAM /*lParam*/, WINBOOL* pfEaten) {
    set_eaten(pfEaten, FALSE);
    return S_OK;
}

HRESULT STDMETHODCALLTYPE TextService::OnKeyDown(
    ITfContext* pic, WPARAM wParam, LPARAM /*lParam*/, WINBOOL* pfEaten) {
    if (!pic || wParam != kProbeKey) {
        set_eaten(pfEaten, FALSE);
        return S_OK;
    }

    HRESULT session_hr = S_OK;
    FixedCharEditSession* session = new (std::nothrow) FixedCharEditSession(pic);
    if (!session) return E_OUTOFMEMORY;

    const HRESULT hr = pic->RequestEditSession(
        m_tid, session, TF_ES_SYNC | TF_ES_READWRITE, &session_hr);
    session->Release();
    set_eaten(pfEaten, TRUE);
    return FAILED(hr) ? hr : session_hr;
}

HRESULT STDMETHODCALLTYPE TextService::OnKeyUp(
    ITfContext* /*pic*/, WPARAM /*wParam*/, LPARAM /*lParam*/, WINBOOL* pfEaten) {
    set_eaten(pfEaten, FALSE);
    return S_OK;
}

HRESULT STDMETHODCALLTYPE TextService::OnPreservedKey(
    ITfContext* /*pic*/, REFGUID /*rguid*/, WINBOOL* pfEaten) {
    set_eaten(pfEaten, FALSE);
    return S_OK;
}

}  // namespace rospinyin::tip
