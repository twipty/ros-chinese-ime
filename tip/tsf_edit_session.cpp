// RosPinyin TIP - ITfEditSession (T0)
// SPDX-License-Identifier: MIT
//
// The one and only commit path in T0. It uses the TSF insertion interface
// directly; T1 will swap the fixed character for the shared engine's UTF-16
// output without touching the COM/TSF shell.

#include "tip_internal.hpp"

namespace rospinyin::tip {

HRESULT STDMETHODCALLTYPE FixedCharEditSession::QueryInterface(REFIID riid,
                                                              void** ppv) {
    if (!ppv) return E_POINTER;
    *ppv = nullptr;
    if (same_guid(riid, kIidIUnknown)) {
        *ppv = static_cast<ITfEditSession*>(this);
        AddRef();
        return S_OK;
    }
    return E_NOINTERFACE;
}

ULONG STDMETHODCALLTYPE FixedCharEditSession::AddRef() {
    return static_cast<ULONG>(++m_ref);
}

ULONG STDMETHODCALLTYPE FixedCharEditSession::Release() {
    const long left = --m_ref;
    if (left == 0) delete this;
    return static_cast<ULONG>(left < 0 ? 0 : left);
}

HRESULT STDMETHODCALLTYPE FixedCharEditSession::DoEditSession(TfEditCookie ec) {
    if (!m_context) return E_INVALIDARG;

    ITfInsertAtSelection* insert = nullptr;
    HRESULT hr = m_context->QueryInterface(
        kIidITfInsertAtSelection, reinterpret_cast<void**>(&insert));
    if (FAILED(hr)) return hr;

    ITfRange* range = nullptr;
    const WCHAR probe_text[] = L"a";
    hr = insert->InsertTextAtSelection(ec, TF_IAF_APPEND, probe_text, 1, &range);
    if (range) range->Release();
    insert->Release();
    return hr;
}

}  // namespace rospinyin::tip
