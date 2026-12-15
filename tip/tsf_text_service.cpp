// RosPinyin TIP - ITfTextInputProcessor implementation (T0)
// SPDX-License-Identifier: MIT
//
// Activate registers the key sink on the TSF keystroke manager. The engine is
// intentionally absent: T0 only proves that TSF can load, activate and drive
// this COM object.

#include "tip_internal.hpp"

#include <new>

namespace rospinyin::tip {

HRESULT TextService::CreateInstance(IUnknown* pUnkOuter, REFIID riid, void** ppv) {
    if (!ppv) return E_POINTER;
    *ppv = nullptr;
    if (pUnkOuter) return CLASS_E_NOAGGREGATION;

    TextService* service = new (std::nothrow) TextService();
    if (!service) return E_OUTOFMEMORY;
    HRESULT hr = service->QueryInterface(riid, ppv);
    service->Release();
    return hr;
}

HRESULT STDMETHODCALLTYPE TextService::QueryInterface(REFIID riid, void** ppv) {
    if (!ppv) return E_POINTER;
    *ppv = nullptr;
    if (same_guid(riid, kIidIUnknown) ||
        same_guid(riid, kIidITfTextInputProcessor)) {
        *ppv = static_cast<ITfTextInputProcessor*>(this);
    } else if (same_guid(riid, kIidITfKeyEventSink)) {
        *ppv = static_cast<ITfKeyEventSink*>(this);
    } else {
        return E_NOINTERFACE;
    }
    AddRef();
    return S_OK;
}

ULONG STDMETHODCALLTYPE TextService::AddRef() {
    const long next = ++m_ref;
    g_live_objects.fetch_add(1, std::memory_order_relaxed);
    return static_cast<ULONG>(next);
}

ULONG STDMETHODCALLTYPE TextService::Release() {
    const long left = --m_ref;
    g_live_objects.fetch_sub(1, std::memory_order_relaxed);
    if (left == 0) delete this;
    return static_cast<ULONG>(left < 0 ? 0 : left);
}

HRESULT STDMETHODCALLTYPE TextService::Activate(ITfThreadMgr* ptim,
                                                 TfClientId tid) {
    if (!ptim) return E_INVALIDARG;
    m_thread_mgr = ptim;
    m_thread_mgr->AddRef();
    m_tid = tid;

    HRESULT hr = m_thread_mgr->QueryInterface(
        kIidITfKeystrokeMgr, reinterpret_cast<void**>(&m_keystroke_mgr));
    if (FAILED(hr)) return hr;

    hr = m_keystroke_mgr->AdviseKeyEventSink(
        m_tid, static_cast<ITfKeyEventSink*>(this), TRUE);
    m_key_sink_advised = SUCCEEDED(hr);
    // Same moment as IMM32's ImeSelect/ImeSetActiveContext: the thread just
    // became a Chinese input target, so the floating toolbar and the tray
    // icon appear. They are hid again by Deactivate/OnSetFocus(FALSE).
    if (m_key_sink_advised) toolbar_activate(this);
    return hr;
}

HRESULT STDMETHODCALLTYPE TextService::Deactivate() {
    toolbar_deactivate(this);
    m_tsf_foreground = false;
    set_active_context(nullptr);
    if (m_key_sink_advised && m_keystroke_mgr) {
        m_keystroke_mgr->UnadviseKeyEventSink(m_tid);
        m_key_sink_advised = false;
    }
    if (m_keystroke_mgr) {
        m_keystroke_mgr->Release();
        m_keystroke_mgr = nullptr;
    }
    if (m_thread_mgr) {
        m_thread_mgr->Release();
        m_thread_mgr = nullptr;
    }
    m_tid = 0;
    return S_OK;
}

}  // namespace rospinyin::tip
