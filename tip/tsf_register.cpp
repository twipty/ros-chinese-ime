// RosPinyin TIP - registration / unregistration (T0)
// SPDX-License-Identifier: MIT
//
// DllRegisterServer / DllUnregisterServer are the T0 probe entry points. They
// NEVER write HKCU\Keyboard Layout\Preload and never call any "set default
// input method" API: the only layout selection is InstallLayoutOrTip, which
// the owner triggers explicitly during T0.2.
//
// InstallLayoutOrTip is resolved dynamically from input.dll so the PE import
// table stays minimal and the CI x64 DLL allowlist can stay strict.

#include "tip_internal.hpp"

#include <cstdio>
#include <cwchar>

namespace rospinyin::tip {
namespace {

// Keep in sync with kClsidRosPinyinTip / kGuidRosPinyinTipProfile in guids.hpp.
// The strings are the "0804:{CLSID}{GUID}" form InstallLayoutOrTip expects.
constexpr WCHAR kLayoutId[] =
    L"0804:{A45DA680-5DA9-4F56-BAB7-9477DCDB62A6}"
    L"{C0F7AF71-7740-40F7-B931-E309A3596618}";

HRESULT call_install_layout_or_tip(DWORD flags) {
    HMODULE input = LoadLibraryW(L"input.dll");
    if (!input) return HRESULT_FROM_WIN32(GetLastError());

    using InstallLayoutOrTipFn = WINBOOL(WINAPI*)(LPCWSTR, DWORD);
    auto fn = reinterpret_cast<InstallLayoutOrTipFn>(
        GetProcAddress(input, "InstallLayoutOrTip"));
    if (!fn) {
        const HRESULT hr = HRESULT_FROM_WIN32(GetLastError());
        FreeLibrary(input);
        return hr;
    }

    const WINBOOL ok = fn(kLayoutId, flags);
    const HRESULT hr = ok ? S_OK : HRESULT_FROM_WIN32(GetLastError());
    FreeLibrary(input);
    return hr;
}

void debug_hr(const wchar_t* what, HRESULT hr) {
    WCHAR line[256];
    std::swprintf(line, 256, L"[rospinyin-tip] %s: hr=0x%08lX\n", what,
             static_cast<unsigned long>(hr));
    OutputDebugStringW(line);
}

HRESULT with_com(HRESULT (WINAPI* body)()) {
    const HRESULT init = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    if (FAILED(init) && init != RPC_E_CHANGED_MODE) return init;
    const bool owns_apartment = SUCCEEDED(init);
    const HRESULT hr = body();
    if (owns_apartment) CoUninitialize();
    return hr;
}

HRESULT WINAPI register_body() {
    ITfInputProcessorProfiles* profiles = nullptr;
    HRESULT hr = TF_CreateInputProcessorProfiles(&profiles);
    if (FAILED(hr)) return hr;

    hr = profiles->Register(kClsidRosPinyinTip);
    if (SUCCEEDED(hr)) {
        const WCHAR description[] = L"RosPinyin TIP T0";
        hr = profiles->AddLanguageProfile(
            kClsidRosPinyinTip, 0x0804, kGuidRosPinyinTipProfile,
            description, static_cast<ULONG>(sizeof(description) / sizeof(WCHAR) - 1),
            L"", 0, 0);
    }
    profiles->Release();
    if (FAILED(hr)) return hr;

    ITfCategoryMgr* categories = nullptr;
    hr = CoCreateInstance(kClsidTfCategoryMgr, nullptr, CLSCTX_INPROC_SERVER,
                          kIidITfCategoryMgr,
                          reinterpret_cast<void**>(&categories));
    if (FAILED(hr)) return hr;
    hr = categories->RegisterCategory(kClsidRosPinyinTip, kCatTipKeyboard,
                                      kClsidRosPinyinTip);
    categories->Release();
    if (FAILED(hr)) return hr;

    return call_install_layout_or_tip(0);
}

HRESULT WINAPI unregister_body() {
    const HRESULT uninstall_hr = call_install_layout_or_tip(ILOT_UNINSTALL);

    ITfInputProcessorProfiles* profiles = nullptr;
    HRESULT hr = TF_CreateInputProcessorProfiles(&profiles);
    if (SUCCEEDED(hr)) {
        // LiberNT reports E_NOTIMPL for RemoveLanguageProfile; the direct
        // registry fallback is handled by the T0 evidence steps, not by
        // silently declaring success here.
        const HRESULT remove_hr = profiles->RemoveLanguageProfile(
            kClsidRosPinyinTip, 0x0804, kGuidRosPinyinTipProfile);
        debug_hr(L"RemoveLanguageProfile", remove_hr);
        const HRESULT unregister_hr = profiles->Unregister(kClsidRosPinyinTip);
        debug_hr(L"Unregister", unregister_hr);
        if (FAILED(unregister_hr)) hr = unregister_hr;
        profiles->Release();
    }

    ITfCategoryMgr* categories = nullptr;
    HRESULT cat_hr = CoCreateInstance(kClsidTfCategoryMgr, nullptr,
                                      CLSCTX_INPROC_SERVER, kIidITfCategoryMgr,
                                      reinterpret_cast<void**>(&categories));
    if (SUCCEEDED(cat_hr)) {
        cat_hr = categories->UnregisterCategory(
            kClsidRosPinyinTip, kCatTipKeyboard, kClsidRosPinyinTip);
        debug_hr(L"UnregisterCategory", cat_hr);
        categories->Release();
    }

    if (FAILED(uninstall_hr)) return uninstall_hr;
    return hr;
}

}  // namespace
}  // namespace rospinyin::tip

extern "C" {

HRESULT WINAPI DllRegisterServer() {
    const HRESULT hr = rospinyin::tip::with_com(&rospinyin::tip::register_body);
    rospinyin::tip::debug_hr(L"DllRegisterServer", hr);
    return hr;
}

HRESULT WINAPI DllUnregisterServer() {
    const HRESULT hr = rospinyin::tip::with_com(&rospinyin::tip::unregister_body);
    rospinyin::tip::debug_hr(L"DllUnregisterServer", hr);
    return hr;
}

}  // extern "C"
