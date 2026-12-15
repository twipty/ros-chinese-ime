// RosPinyin TIP - registration / unregistration (T0)
// SPDX-License-Identifier: MIT
//
// DllRegisterServer / DllUnregisterServer are the T0 probe entry points. They
// NEVER write HKCU\Keyboard Layout\Preload and never call any "set default
// input method" API. The only layout selection is InstallLayoutOrTip, which
// the owner triggers explicitly during T0.2.
//
// InstallLayoutOrTip is resolved dynamically from input.dll so the PE import
// table stays minimal and the CI x64 DLL allowlist can stay strict. On a
// platform that does not export it, the narrow fallback writes only the
// per-user SortOrder entry; it never creates a default profile.

#include "tip_internal.hpp"

#include <cstdio>
#include <cstdlib>
#include <cwchar>
#include <string>

namespace rospinyin::tip {
namespace {

// Keep in sync with kClsidRosPinyinTip / kGuidRosPinyinTipProfile in guids.hpp.
// The strings are the "0804:{CLSID}{GUID}" form InstallLayoutOrTip expects.
constexpr WCHAR kLayoutId[] =
    L"0804:{A45DA680-5DA9-4F56-BAB7-9477DCDB62A6}"
    L"{C0F7AF71-7740-40F7-B931-E309A3596618}";
constexpr WCHAR kClsidString[] = L"{A45DA680-5DA9-4F56-BAB7-9477DCDB62A6}";
constexpr WCHAR kProfileString[] = L"{C0F7AF71-7740-40F7-B931-E309A3596618}";

// HKEY_CLASSES_ROOT is already the merged SOFTWARE\Classes view; prefixing
// SOFTWARE\Classes here would create a nested, invisible key.
constexpr WCHAR kClsidKeyPath[] =
    L"CLSID\\{A45DA680-5DA9-4F56-BAB7-9477DCDB62A6}\\InprocServer32";
// register_com_server creates the CLSID parent implicitly through
// open_or_create, so unregister must remove the whole CLSID key: deleting only
// InprocServer32 leaves an empty {A45DA680-...} behind and T0.4 can never
// report "no residue".
constexpr WCHAR kClsidRootPath[] =
    L"CLSID\\{A45DA680-5DA9-4F56-BAB7-9477DCDB62A6}";
constexpr WCHAR kUserProfilePath[] =
    L"SOFTWARE\\Microsoft\\CTF\\TIP\\{A45DA680-5DA9-4F56-BAB7-9477DCDB62A6}"
    L"\\LanguageProfile\\0x00000804"
    L"\\{C0F7AF71-7740-40F7-B931-E309A3596618}";
constexpr WCHAR kSortOrderPath[] =
    L"SOFTWARE\\Microsoft\\CTF\\SortOrder\\AssemblyItem\\0x00000804"
    L"\\{34745C63-B2F0-4784-8B67-5E12C8701A31}";

// The MACHINE copy of the same profile. LiberNT's EnumLanguageProfiles reads
// this tree and nothing else: a profile written only by
// ITfInputProcessorProfiles::AddLanguageProfile (HKCU) is invisible to every
// consumer, so /tsf reported success while the harness counted 0804 profiles
// = 0 for our CLSID (measured 2026-12-14, harness r3-t2-nihao-4..9). The same
// key written into HKLM shows up immediately, which is also how msctfime's own
// entry is registered. InstallLayoutOrTip cannot stand in for it on this build:
// the export exists but writes nothing (it answers TRUE for install AND for
// uninstall, then leaves the tree untouched).
constexpr WCHAR kMachineTipRoot[] =
    L"SOFTWARE\\Microsoft\\CTF\\TIP\\{A45DA680-5DA9-4F56-BAB7-9477DCDB62A6}";
constexpr WCHAR kMachineProfilePath[] =
    L"SOFTWARE\\Microsoft\\CTF\\TIP\\{A45DA680-5DA9-4F56-BAB7-9477DCDB62A6}"
    L"\\LanguageProfile\\0x00000804"
    L"\\{C0F7AF71-7740-40F7-B931-E309A3596618}";
// ITfCategoryMgr::RegisterCategory is per-user as well; the keyboard category
// item has to exist in the machine tree for the profile to be pickable.
constexpr WCHAR kMachineCategoryPath[] =
    L"SOFTWARE\\Microsoft\\CTF\\TIP\\{A45DA680-5DA9-4F56-BAB7-9477DCDB62A6}"
    L"\\Category\\Item\\{A45DA680-5DA9-4F56-BAB7-9477DCDB62A6}"
    L"\\{34745C63-B2F0-4784-8B67-5E12C8701A31}";
constexpr WCHAR kTipDescription[] = L"RosPinyin";

class RegKey {
public:
    RegKey() = default;
    ~RegKey() {
        if (handle_) RegCloseKey(handle_);
    }
    RegKey(const RegKey&) = delete;
    RegKey& operator=(const RegKey&) = delete;

    HKEY get() const { return handle_; }
    HKEY* address() { return &handle_; }

private:
    HKEY handle_{nullptr};
};

HRESULT open_or_create(HKEY root, const WCHAR* path, REGSAM sam, RegKey& key) {
    LONG lr = RegOpenKeyExW(root, path, 0, sam, key.address());
    if (lr == ERROR_SUCCESS) return S_OK;
    if (lr != ERROR_FILE_NOT_FOUND) return HRESULT_FROM_WIN32(lr);
    lr = RegCreateKeyExW(root, path, 0, nullptr, REG_OPTION_NON_VOLATILE,
                         sam | KEY_QUERY_VALUE, nullptr, key.address(), nullptr);
    return lr == ERROR_SUCCESS ? S_OK : HRESULT_FROM_WIN32(lr);
}

HRESULT set_string(HKEY key, const WCHAR* name, const WCHAR* value) {
    const DWORD bytes = static_cast<DWORD>((std::wcslen(value) + 1) * sizeof(WCHAR));
    const LONG lr = RegSetValueExW(key, name, 0, REG_SZ,
                                   reinterpret_cast<const BYTE*>(value), bytes);
    return lr == ERROR_SUCCESS ? S_OK : HRESULT_FROM_WIN32(lr);
}

HRESULT set_dword(HKEY key, const WCHAR* name, DWORD value) {
    const LONG lr = RegSetValueExW(key, name, 0, REG_DWORD,
                                   reinterpret_cast<const BYTE*>(&value),
                                   sizeof(value));
    return lr == ERROR_SUCCESS ? S_OK : HRESULT_FROM_WIN32(lr);
}

HRESULT read_string(HKEY key, const WCHAR* name, std::wstring& value) {
    DWORD type = 0;
    DWORD bytes = 0;
    LONG lr = RegQueryValueExW(key, name, nullptr, &type, nullptr, &bytes);
    if (lr != ERROR_SUCCESS) return HRESULT_FROM_WIN32(lr);
    if (type != REG_SZ || bytes == 0 || bytes > 4096) return E_FAIL;

    std::wstring buffer(bytes / sizeof(WCHAR), L'\0');
    lr = RegQueryValueExW(key, name, nullptr, &type,
                          reinterpret_cast<BYTE*>(buffer.data()), &bytes);
    if (lr != ERROR_SUCCESS) return HRESULT_FROM_WIN32(lr);
    value.assign(buffer.c_str());
    return S_OK;
}

HRESULT delete_key_tree(HKEY root, const WCHAR* path) {
    {
        RegKey key;
        const LONG opened = RegOpenKeyExW(
            root, path, 0, KEY_ENUMERATE_SUB_KEYS | KEY_QUERY_VALUE,
            key.address());
        if (opened == ERROR_FILE_NOT_FOUND) return S_OK;
        if (opened != ERROR_SUCCESS) return HRESULT_FROM_WIN32(opened);

        for (;;) {
            WCHAR name[256]{};
            DWORD size = 256;
            const LONG lr = RegEnumKeyExW(key.get(), 0, name, &size, nullptr,
                                          nullptr, nullptr, nullptr);
            if (lr == ERROR_NO_MORE_ITEMS) break;
            if (lr != ERROR_SUCCESS) return HRESULT_FROM_WIN32(lr);
            const std::wstring child = std::wstring(path) + L"\\" + name;
            const HRESULT hr = delete_key_tree(root, child.c_str());
            if (FAILED(hr)) return hr;
        }
    }

    const LONG lr = RegDeleteKeyW(root, path);
    if (lr == ERROR_SUCCESS || lr == ERROR_FILE_NOT_FOUND) return S_OK;
    return HRESULT_FROM_WIN32(lr);
}

// The platform's input indicator reads LanguageProfile\IconFile to paint the
// IME brand icon. An empty value leaves only the language label ("简体"/"英")
// on Windows 11 even though the TIP is active (owner 2026-12-15, DEF-023).
// DllRegisterServer runs inside regsvr32, so GetModuleFileNameW(nullptr, ...)
// would name the host; use the real DLL handle captured in DllMain.
HRESULT own_dll_path(std::wstring& out) {
    WCHAR dll_path[MAX_PATH]{};
    const DWORD length = GetModuleFileNameW(g_dll_module, dll_path, MAX_PATH);
    if (length == 0) return HRESULT_FROM_WIN32(GetLastError());
    if (length >= MAX_PATH) return HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER);
    out.assign(dll_path, length);
    return S_OK;
}

HRESULT register_com_server() {
    std::wstring dll_path;
    HRESULT hr = own_dll_path(dll_path);
    if (FAILED(hr)) return hr;

    RegKey key;
    hr = open_or_create(HKEY_CLASSES_ROOT, kClsidKeyPath,
                        KEY_SET_VALUE, key);
    if (FAILED(hr)) return hr;
    hr = set_string(key.get(), nullptr, dll_path.c_str());
    if (FAILED(hr)) return hr;
    return set_string(key.get(), L"ThreadingModel", L"Apartment");
}

HRESULT unregister_com_server() {
    return delete_key_tree(HKEY_CLASSES_ROOT, kClsidRootPath);
}

HRESULT register_user_enable() {
    RegKey key;
    HRESULT hr = open_or_create(HKEY_CURRENT_USER, kUserProfilePath,
                                KEY_SET_VALUE, key);
    if (FAILED(hr)) return hr;
    return set_dword(key.get(), L"Enable", 1);
}

HRESULT unregister_user_enable() {
    {
        RegKey key;
        const LONG opened = RegOpenKeyExW(
            HKEY_CURRENT_USER, kUserProfilePath, 0,
            KEY_QUERY_VALUE | KEY_SET_VALUE, key.address());
        if (opened == ERROR_FILE_NOT_FOUND) return S_OK;
        if (opened != ERROR_SUCCESS) return HRESULT_FROM_WIN32(opened);
        const LONG lr = RegDeleteValueW(key.get(), L"Enable");
        if (lr != ERROR_SUCCESS && lr != ERROR_FILE_NOT_FOUND) {
            return HRESULT_FROM_WIN32(lr);
        }
    }
    // The profile key may still hold values owned by TSF; removing just our
    // value is enough, and a non-empty key is left untouched.
    RegDeleteKeyW(HKEY_CURRENT_USER, kUserProfilePath);
    return S_OK;
}

// Additive machine-wide registration: create only what is missing, never
// overwrite a Description another install already put there (a second /tsf on
// top of a working one must be a no-op, like the rest of the installer).
HRESULT register_machine_profile() {
    RegKey profile;
    HRESULT hr = open_or_create(HKEY_LOCAL_MACHINE, kMachineProfilePath,
                                KEY_SET_VALUE | KEY_QUERY_VALUE, profile);
    if (FAILED(hr)) return hr;
    {
        std::wstring existing;
        if (FAILED(read_string(profile.get(), L"Description", existing))) {
            hr = set_string(profile.get(), L"Description", kTipDescription);
            if (FAILED(hr)) return hr;
        }
    }
    hr = set_dword(profile.get(), L"Enable", 1);
    if (FAILED(hr)) return hr;
    {
        std::wstring dll_path;
        hr = own_dll_path(dll_path);
        if (FAILED(hr)) return hr;
        hr = set_string(profile.get(), L"IconFile", dll_path.c_str());
        if (FAILED(hr)) return hr;
        hr = set_dword(profile.get(), L"IconIndex", 0);
        if (FAILED(hr)) return hr;
    }

    RegKey item;
    return open_or_create(HKEY_LOCAL_MACHINE, kMachineCategoryPath,
                          KEY_SET_VALUE, item);
}

HRESULT unregister_machine_profile() {
    // We own the whole {CLSID} subtree under CTF\TIP -- nothing else writes
    // there for us -- so removing it wholesale is the symmetric cleanup.
    return delete_key_tree(HKEY_LOCAL_MACHINE, kMachineTipRoot);
}

bool sort_order_entry_matches(HKEY parent, const WCHAR* child) {
    RegKey key;
    if (RegOpenKeyExW(parent, child, 0, KEY_QUERY_VALUE, key.address()) !=
        ERROR_SUCCESS) {
        return false;
    }
    std::wstring clsid;
    std::wstring profile;
    if (FAILED(read_string(key.get(), L"CLSID", clsid)) ||
        FAILED(read_string(key.get(), L"Profile", profile))) {
        return false;
    }
    return clsid == kClsidString && profile == kProfileString;
}

unsigned long next_sort_order_index(HKEY parent) {
    unsigned long highest = 0;
    for (DWORD index = 0;; ++index) {
        WCHAR name[64]{};
        DWORD size = 64;
        const LONG lr = RegEnumKeyExW(parent, index, name, &size, nullptr,
                                      nullptr, nullptr, nullptr);
        if (lr == ERROR_NO_MORE_ITEMS || lr != ERROR_SUCCESS) break;
        const unsigned long parsed = std::wcstoul(name, nullptr, 10);
        if (parsed > highest) highest = parsed;
    }
    return highest + 1;
}

HRESULT install_sort_order_fallback() {
    RegKey parent;
    HRESULT hr = open_or_create(HKEY_CURRENT_USER, kSortOrderPath,
                                KEY_ENUMERATE_SUB_KEYS | KEY_QUERY_VALUE |
                                    KEY_CREATE_SUB_KEY,
                                parent);
    if (FAILED(hr)) return hr;

    for (DWORD index = 0;; ++index) {
        WCHAR name[64]{};
        DWORD size = 64;
        const LONG lr = RegEnumKeyExW(parent.get(), index, name, &size, nullptr,
                                      nullptr, nullptr, nullptr);
        if (lr == ERROR_NO_MORE_ITEMS) break;
        if (lr != ERROR_SUCCESS) return HRESULT_FROM_WIN32(lr);
        if (sort_order_entry_matches(parent.get(), name)) return S_OK;
    }

    const std::wstring child_path =
        std::wstring(kSortOrderPath) + L"\\" +
        [](unsigned long value) {
            WCHAR name[32]{};
            std::swprintf(name, 32, L"%08lu", value);
            return std::wstring(name);
        }(next_sort_order_index(parent.get()));
    RegKey entry;
    hr = open_or_create(HKEY_CURRENT_USER, child_path.c_str(), KEY_SET_VALUE,
                        entry);
    if (FAILED(hr)) return hr;
    hr = set_string(entry.get(), L"CLSID", kClsidString);
    if (FAILED(hr)) return hr;
    hr = set_string(entry.get(), L"Profile", kProfileString);
    if (FAILED(hr)) return hr;
    return set_dword(entry.get(), L"KeyboardLayout", 0);
}

HRESULT uninstall_sort_order_fallback() {
    RegKey parent;
    const LONG opened = RegOpenKeyExW(
        HKEY_CURRENT_USER, kSortOrderPath, 0,
        KEY_ENUMERATE_SUB_KEYS | KEY_QUERY_VALUE, parent.address());
    if (opened == ERROR_FILE_NOT_FOUND) return S_OK;
    if (opened != ERROR_SUCCESS) return HRESULT_FROM_WIN32(opened);

    // Deleting an entry shifts every later index down by one, so the index may
    // only advance when nothing was removed. Advancing unconditionally would
    // skip siblings; never advancing would re-read the same name forever.
    for (DWORD index = 0;;) {
        WCHAR name[64]{};
        DWORD size = 64;
        const LONG lr = RegEnumKeyExW(parent.get(), index, name, &size, nullptr,
                                      nullptr, nullptr, nullptr);
        if (lr == ERROR_NO_MORE_ITEMS) break;
        if (lr != ERROR_SUCCESS) return HRESULT_FROM_WIN32(lr);
        if (!sort_order_entry_matches(parent.get(), name)) {
            ++index;
            continue;
        }
        const std::wstring child_path =
            std::wstring(kSortOrderPath) + L"\\" + name;
        const HRESULT hr = delete_key_tree(HKEY_CURRENT_USER,
                                           child_path.c_str());
        if (FAILED(hr)) return hr;
    }
    return S_OK;
}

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
    HRESULT hr = register_com_server();
    if (FAILED(hr)) return hr;

    ITfInputProcessorProfiles* profiles = nullptr;
    hr = TF_CreateInputProcessorProfiles(&profiles);
    if (FAILED(hr)) return hr;

    hr = profiles->Register(kClsidRosPinyinTip);
    if (SUCCEEDED(hr)) {
        const WCHAR description[] = L"RosPinyin TIP T0";
        std::wstring icon_file;
        HRESULT icon_hr = own_dll_path(icon_file);
        if (FAILED(icon_hr)) {
            profiles->Release();
            return icon_hr;
        }
        hr = profiles->AddLanguageProfile(
            kClsidRosPinyinTip, 0x0804, kGuidRosPinyinTipProfile,
            description, static_cast<ULONG>(sizeof(description) / sizeof(WCHAR) - 1),
            icon_file.c_str(), static_cast<ULONG>(icon_file.size()), 0);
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

    hr = register_user_enable();
    if (FAILED(hr)) return hr;

    hr = call_install_layout_or_tip(0);
    if (hr == HRESULT_FROM_WIN32(ERROR_PROC_NOT_FOUND)) {
        debug_hr(L"InstallLayoutOrTip missing; SortOrder fallback", hr);
        hr = install_sort_order_fallback();
    }

    // LAST, not before InstallLayoutOrTip: on LiberNT that call re-syncs the
    // machine profile key from its own template and drops the Enable value
    // (measured 2026-12-14: Description + IconFile present, Enable absent, and
    // the profile then absent from EnumLanguageProfiles while msctfime's
    // Enable=1 entry was listed). Writing Enable after ILOT survives.
    // A non-elevated regsvr32 cannot write HKLM, which is fine on a real
    // Windows install where the per-user registration is the one that counts.
    const HRESULT machine_hr = register_machine_profile();
    debug_hr(L"register_machine_profile", machine_hr);
    if (FAILED(machine_hr) &&
        machine_hr != HRESULT_FROM_WIN32(ERROR_ACCESS_DENIED)) {
        return machine_hr;
    }
    return hr;
}

HRESULT WINAPI unregister_body() {
    // Do not gate the per-user cleanup on InstallLayoutOrTip's result. On
    // LiberNT 4b393a4 the export EXISTS and answers TRUE without removing the
    // SortOrder entry, so a "only clean up when the API fails" rule silently
    // skipped it and T0.4 kept finding our entry. The fallback only deletes
    // entries that carry our own CLSID+Profile, so running it unconditionally
    // is safe and idempotent; its result is what decides the cleanup outcome.
    const HRESULT ilot_hr = call_install_layout_or_tip(ILOT_UNINSTALL);
    debug_hr(L"InstallLayoutOrTip", ilot_hr);
    const HRESULT sort_hr = uninstall_sort_order_fallback();
    debug_hr(L"uninstall_sort_order_fallback", sort_hr);
    if (FAILED(sort_hr)) return sort_hr;

    HRESULT hr = S_OK;
    ITfInputProcessorProfiles* profiles = nullptr;
    HRESULT profiles_hr = TF_CreateInputProcessorProfiles(&profiles);
    if (SUCCEEDED(profiles_hr)) {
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
    } else {
        hr = profiles_hr;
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
        if (FAILED(cat_hr) && SUCCEEDED(hr)) hr = cat_hr;
    }

    const HRESULT enable_hr = unregister_user_enable();
    debug_hr(L"unregister_user_enable", enable_hr);
    const HRESULT machine_hr = unregister_machine_profile();
    debug_hr(L"unregister_machine_profile", machine_hr);
    const HRESULT com_hr = unregister_com_server();
    debug_hr(L"unregister_com_server", com_hr);

    if (FAILED(hr)) return hr;
    if (FAILED(enable_hr)) return enable_hr;
    if (FAILED(machine_hr)) return machine_hr;
    return com_hr;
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
