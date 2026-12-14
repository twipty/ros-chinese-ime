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
    // Hosts may ask for ITfEditSession identity before invoking DoEditSession;
    // T0 only answered IUnknown, which made that probe fail with E_NOINTERFACE.
    if (same_guid(riid, kIidIUnknown) || same_guid(riid, kIidITfEditSession)) {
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
    // dwFlags here is the TF_IAS_* set, not TF_IAF_* (that belongs to
    // ITfRange::SetText). 0 inserts the text and returns the range; asking for
    // TF_IAS_NOQUERY would require a null ppRange. An empty commit is a no-op.
    if (m_text.empty()) {
        insert->Release();
        return S_OK;
    }
    hr = insert->InsertTextAtSelection(ec, 0, m_text.c_str(),
                                       static_cast<ULONG>(m_text.size()), &range);
    if (range) range->Release();
    insert->Release();
    return hr;
}

}  // namespace rospinyin::tip
