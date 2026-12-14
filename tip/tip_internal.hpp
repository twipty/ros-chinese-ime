// RosPinyin TIP - TSF frontend internal declarations
// SPDX-License-Identifier: MIT
//
// T0 proved the chain (COM -> Activate -> key sink -> ITfEditSession ->
// ITfInsertAtSelection -> unregister). T1 keeps the shell and swaps the fixed
// character for text produced by the shared imfw key policy + pinyin engine.

#pragma once

#include <windows.h>
#include <msctf.h>

#include <atomic>
#include <string>
#include <utility>

#include "guids.hpp"

namespace rospinyin::tip {

// COM lifetime counters, shared by the class factory and DllCanUnloadNow.
extern std::atomic<long> g_server_locks;
extern std::atomic<long> g_live_objects;

// Real DLL module handle captured in DllMain. DllRegisterServer must write the
// TIP's own absolute path into InprocServer32, not the regsvr32 host path.
extern HMODULE g_dll_module;

class TextService;

class ClassFactory : public IClassFactory {
public:
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override;
    ULONG STDMETHODCALLTYPE AddRef() override;
    ULONG STDMETHODCALLTYPE Release() override;
    HRESULT STDMETHODCALLTYPE CreateInstance(IUnknown* pUnkOuter, REFIID riid,
                                             void** ppv) override;
    HRESULT STDMETHODCALLTYPE LockServer(WINBOOL fLock) override;

private:
    long m_ref{1};
};

class TextService : public ITfTextInputProcessor, public ITfKeyEventSink {
public:
    static HRESULT CreateInstance(IUnknown* pUnkOuter, REFIID riid, void** ppv);

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override;
    ULONG STDMETHODCALLTYPE AddRef() override;
    ULONG STDMETHODCALLTYPE Release() override;

    // ITfTextInputProcessor
    HRESULT STDMETHODCALLTYPE Activate(ITfThreadMgr* ptim, TfClientId tid) override;
    HRESULT STDMETHODCALLTYPE Deactivate() override;

    // ITfKeyEventSink
    HRESULT STDMETHODCALLTYPE OnSetFocus(WINBOOL fForeground) override;
    HRESULT STDMETHODCALLTYPE OnTestKeyDown(ITfContext* pic, WPARAM wParam,
                                           LPARAM lParam, WINBOOL* pfEaten) override;
    HRESULT STDMETHODCALLTYPE OnTestKeyUp(ITfContext* pic, WPARAM wParam,
                                         LPARAM lParam, WINBOOL* pfEaten) override;
    HRESULT STDMETHODCALLTYPE OnKeyDown(ITfContext* pic, WPARAM wParam,
                                       LPARAM lParam, WINBOOL* pfEaten) override;
    HRESULT STDMETHODCALLTYPE OnKeyUp(ITfContext* pic, WPARAM wParam,
                                     LPARAM lParam, WINBOOL* pfEaten) override;
    HRESULT STDMETHODCALLTYPE OnPreservedKey(ITfContext* pic, REFGUID rguid,
                                            WINBOOL* pfEaten) override;

private:
    TextService() = default;
    ~TextService() = default;

    long m_ref{1};
    ITfThreadMgr* m_thread_mgr{nullptr};
    ITfKeystrokeMgr* m_keystroke_mgr{nullptr};
    TfClientId m_tid{0};
    bool m_key_sink_advised{false};
};

// One edit session, one text to insert. T0 passed L"a"; T1 passes the engine's
// UTF-16 commit. The class name stays stable because the T0 gate pins the
// ITfEditSession identity and TF_IAS_* flag behaviour on this type.
class FixedCharEditSession : public ITfEditSession {
public:
    FixedCharEditSession(ITfContext* context, std::wstring text)
        : m_context(context), m_text(std::move(text)) {
        if (m_context) m_context->AddRef();
    }

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override;
    ULONG STDMETHODCALLTYPE AddRef() override;
    ULONG STDMETHODCALLTYPE Release() override;
    HRESULT STDMETHODCALLTYPE DoEditSession(TfEditCookie ec) override;

private:
    ~FixedCharEditSession() {
        if (m_context) m_context->Release();
    }

    long m_ref{1};
    ITfContext* m_context{nullptr};
    std::wstring m_text;
};

}  // namespace rospinyin::tip
