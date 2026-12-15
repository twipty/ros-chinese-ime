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

    // The context the last key arrived on. The floating toolbar is a thread-
    // level window, but the state it paints lives in the per-context session;
    // this is the pointer the toolbar bridge (tsf_toolbar.cpp) and the tray
    // icon (tsf_tray.cpp) read and mutate.
    void set_active_context(ITfContext* pic);
    ITfContext* active_context() const { return m_active_ctx; }
    TfClientId client_id() const { return m_tid; }
    // Before the first key there is no pic yet: take the focused document's
    // top context from the thread manager so the toolbar/tray already act on
    // the real session (Activate, OnSetFocus(TRUE), tray click).
    void adopt_focus_context();
    // True when this thread's TSF document manager has a top (editable)
    // context. This is the TSF-side half of "the TIP owns the foreground UI";
    // tsf_tray.cpp cross-checks it against the Win32 foreground thread.
    bool has_focus_document() const;
    // OnSetFocus / key events: this TIP thread is the one TSF gave the input
    // focus. Real Windows hosts can return GetFocus()==nullptr right after a
    // focus hand-over (Win+D/Alt+Tab) while keys still arrive here (DEF-024),
    // so the foreground predicate needs this per-thread signal as well.
    void set_tsf_foreground(bool on) { m_tsf_foreground = on; }
    bool has_input_focus() const {
        return m_tsf_foreground || m_active_ctx != nullptr ||
               has_focus_document();
    }

private:
    TextService() = default;
    ~TextService() = default;

    long m_ref{1};
    ITfThreadMgr* m_thread_mgr{nullptr};
    ITfKeystrokeMgr* m_keystroke_mgr{nullptr};
    TfClientId m_tid{0};
    bool m_key_sink_advised{false};
    bool m_tsf_foreground{false};
    ITfContext* m_active_ctx{nullptr};
};

// Floating toolbar + notification-area icon, the TSF counterpart of the IMM32
// activate_session()/UiToolbarShow() pair (tsf_toolbar.cpp / tsf_tray.cpp).
// activate/Deactivate follow ITfTextInputProcessor; set_focus follows
// ITfKeyEventSink::OnSetFocus; sync repaints after a key changed the state.
void toolbar_activate(TextService* service);
void toolbar_deactivate(TextService* service);
void toolbar_set_focus(TextService* service, bool foreground);
void toolbar_sync(TextService* service);
// DEF-020 A: one reconciliation pass over every active TextService in this
// process. Called by the tray window's low-frequency WM_TIMER watchdog.
void toolbar_watchdog_tick();

// DEF-020 A: the single foreground predicate. TSF focus document is primary;
// Win32 foreground thread only cross-checks. No platform/version sniffing.
bool tip_has_foreground_focus(TextService* service);

// Notification-area icon (tsf_tray.cpp). show/hide are called from the
// toolbar lifecycle above; the icon is owned by the foreground TIP only.
void tray_show(TextService* service);
void tray_hide(TextService* service);
void tray_watchdog_start();
void tray_watchdog_stop();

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
