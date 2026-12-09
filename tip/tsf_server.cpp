// RosPinyin TIP - DLL entry points and class factory
// SPDX-License-Identifier: MIT
//
// T0 COM shell. The class factory creates only the fixed-character text
// service; DllCanUnloadNow keeps the server alive while any object or lock is
// outstanding so `InstallLayoutOrTip` cannot activate a half-unloaded DLL.

#include "tip_internal.hpp"

#include <atomic>
#include <new>

namespace rospinyin::tip {

std::atomic<long> g_server_locks{0};
std::atomic<long> g_live_objects{0};
HMODULE g_dll_module{nullptr};

HRESULT STDMETHODCALLTYPE ClassFactory::QueryInterface(REFIID riid, void** ppv) {
    if (!ppv) return E_POINTER;
    *ppv = nullptr;
    if (same_guid(riid, kIidIUnknown) || same_guid(riid, kIidIClassFactory)) {
        *ppv = static_cast<IClassFactory*>(this);
        AddRef();
        return S_OK;
    }
    return E_NOINTERFACE;
}

ULONG STDMETHODCALLTYPE ClassFactory::AddRef() {
    return static_cast<ULONG>(++m_ref);
}

ULONG STDMETHODCALLTYPE ClassFactory::Release() {
    const long left = --m_ref;
    if (left == 0) delete this;
    return static_cast<ULONG>(left < 0 ? 0 : left);
}

HRESULT STDMETHODCALLTYPE ClassFactory::CreateInstance(IUnknown* pUnkOuter,
                                                       REFIID riid, void** ppv) {
    if (!ppv) return E_POINTER;
    *ppv = nullptr;
    if (pUnkOuter) return CLASS_E_NOAGGREGATION;
    return TextService::CreateInstance(nullptr, riid, ppv);
}

HRESULT STDMETHODCALLTYPE ClassFactory::LockServer(WINBOOL fLock) {
    g_server_locks.fetch_add(fLock ? 1 : -1, std::memory_order_relaxed);
    return S_OK;
}

}  // namespace rospinyin::tip

extern "C" {

BOOL WINAPI DllMain(HINSTANCE module, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        rospinyin::tip::g_dll_module = reinterpret_cast<HMODULE>(module);
    }
    if (reason == DLL_PROCESS_DETACH) {
        // No thread-owned resources in T0; TSF releases its own references.
    }
    return TRUE;
}

HRESULT WINAPI DllGetClassObject(REFCLSID rclsid, REFIID riid, void** ppv) {
    using namespace rospinyin::tip;
    if (!ppv) return E_POINTER;
    *ppv = nullptr;
    if (!same_guid(rclsid, kClsidRosPinyinTip)) return CLASS_E_CLASSNOTAVAILABLE;
    ClassFactory* factory = new (std::nothrow) ClassFactory();
    if (!factory) return E_OUTOFMEMORY;
    HRESULT hr = factory->QueryInterface(riid, ppv);
    factory->Release();
    return hr;
}

HRESULT WINAPI DllCanUnloadNow() {
    using namespace rospinyin::tip;
    if (g_server_locks.load(std::memory_order_relaxed) == 0 &&
        g_live_objects.load(std::memory_order_relaxed) == 0) {
        return S_OK;
    }
    return S_FALSE;
}

}  // extern "C"
