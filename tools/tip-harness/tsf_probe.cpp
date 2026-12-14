// RosPinyin TIP harness - TSF side observation (ThreadMgr, profiles, modules)
// SPDX-License-Identifier: MIT
//
// Why this exists: the eighth step of the chain (the TIP actually being
// activated) happens inside the host process and leaves no trace in Notepad.
// The previous round burned a day on exactly this: GetActiveLanguageProfile
// answered S_OK while TIP::Activate was never called, and an external tasklist
// probe could not tell "DLL present" from "DLL instantiated".
//
// This module answers three questions from inside the process:
//   1. Can this thread create a TSF ThreadMgr at all (TF_CreateThreadMgr hr)?
//   2. Does the user profile hold the RosPinyin language profile for 0x0804?
//   3. Is msctfime.ime / msctf.dll / rospinyin-tip.dll mapped into this process?
//
// Deliberate non-assertions: ITfThreadMgr::GetFocus returning S_OK with a null
// focus is *data*, not a failure. On 2026-12-09 a self-built window without a
// document manager reported "key sink broken" and that false negative cost a
// round; the harness records the value and lets the caller judge.
//
// Shared entry points are declared here rather than in a header because the S1
// manifest fixed the harness at eleven files; see harness_log.cpp.

#include <windows.h>
#include <winternl.h>  // _TEB/PEB: the AppCompatFlags 0x100 gate
#include <msctf.h>
#include <psapi.h>

#include <cstdio>
#include <cstring>

// tip/guids.hpp - the frozen identity, read-only. Reusing it is the only way
// to keep the probe pointing at the same CLSID the product registers (K1).
#include "guids.hpp"

// harness_log.cpp
void rp_h_log(const char* tag, const char* key, const char* value);
void rp_h_logf(const char* tag, const char* key, const char* fmt, ...);
void rp_h_fail(const char* step, const char* fmt, ...);

namespace {

bool g_com_ready = false;

const wchar_t* const kWatchModules[] = {L"msctfime.ime", L"msctf.dll",
                                        L"rospinyin-tip.dll"};

void log_hr(const char* key, HRESULT hr) {
    rp_h_logf("TSF", key, "hr=0x%08lX", static_cast<unsigned long>(hr));
}

// GUID -> text without pulling in StringFromGUID2's brace formatting rules,
// so the grep-able form matches the registry spelling used everywhere else.
void guid_text(REFGUID g, char* out, size_t cap) {
    std::snprintf(out, cap, "%08lX-%04X-%04X-%02X%02X-%02X%02X%02X%02X%02X%02X",
                  static_cast<unsigned long>(g.Data1), g.Data2, g.Data3,
                  g.Data4[0], g.Data4[1], g.Data4[2], g.Data4[3], g.Data4[4],
                  g.Data4[5], g.Data4[6], g.Data4[7]);
}

// Returns how many of the enumerated profiles carry the RosPinyin CLSID.
// Both 0x0409 and 0x0804 are asked on purpose: the product registers its
// language profile under 0804, while a host that only ever sees 0409 can still
// enumerate it - and which of the two lists is empty is itself a finding.
unsigned probe_profiles(LANGID langid) {
    ITfInputProcessorProfiles* profiles = nullptr;
    HRESULT hr = CoCreateInstance(CLSID_TF_InputProcessorProfiles, nullptr,
                                 CLSCTX_INPROC_SERVER,
                                 IID_ITfInputProcessorProfiles,
                                 reinterpret_cast<void**>(&profiles));
    log_hr("CoCreateInstance(InputProcessorProfiles)", hr);
    if (FAILED(hr) || profiles == nullptr) return 0;

    IEnumTfLanguageProfiles* iter = nullptr;
    hr = profiles->EnumLanguageProfiles(langid, &iter);
    rp_h_logf("TSF", "EnumLanguageProfiles", "langid=0x%04X hr=0x%08lX",
              langid, static_cast<unsigned long>(hr));
    if (FAILED(hr) || iter == nullptr) {
        profiles->Release();
        return 0;
    }

    unsigned total = 0;
    unsigned rospinyin = 0;
    TF_LANGUAGEPROFILE item;
    ULONG fetched = 0;
    while (iter->Next(1, &item, &fetched) == S_OK && fetched == 1) {
        ++total;
        char clsid[64], guid_profile[64];
        guid_text(item.clsid, clsid, sizeof(clsid));
        guid_text(item.guidProfile, guid_profile, sizeof(guid_profile));
        rp_h_logf("TSF", "profile",
                  "langid=0x%04X clsid=%s guid=%s active=%d", langid, clsid,
                  guid_profile, item.fActive ? 1 : 0);
        if (IsEqualGUID(item.clsid, rospinyin::tip::kClsidRosPinyinTip)) {
            ++rospinyin;
        }
    }
    iter->Release();
    profiles->Release();

    rp_h_logf("TSF", "profile_count", "langid=0x%04X total=%u rospinyin=%u",
              langid, total, rospinyin);
    return rospinyin;
}

}  // namespace

// S9 (2026-12-14): locate the exact moment AtsList.active flips 0->1.
// source-confirm-20261214.md §3 proved the phenomenon (active=1 when
// registered, 0 in the control) but could not statically find any caller of
// ActivateLanguageProfile -- the only writer of AtsList. The host is the only
// place that can observe the flip, so this probe is self-contained: idempotent
// COM init + its own profiles object, callable on either side of BOTH
// ImmGetContext (imm32_watch.cpp) and TF_CreateThreadMgr (below), which live
// in different translation units.
//
// Two signals are recorded on purpose:
//   - GetActiveLanguageProfile(CLSID) -> langid + profile guid
//   - fActive from EnumLanguageProfiles(0x0804) -> the field every existing
//     harness log has called "active" (inputprocessor.cpp:1176 maps it from
//     get_active_textservice, which reads AtsList).
// Recording both keeps the flip unambiguous even if one API is E_NOTIMPL on
// this guest (ActivateProfile and ChangeCurrentLanguage already are).
void rp_h_s9_active(const char* when) {
    HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    const bool com_ok = SUCCEEDED(hr) || hr == RPC_E_CHANGED_MODE;

    ITfInputProcessorProfiles* profiles = nullptr;
    if (com_ok) {
        hr = CoCreateInstance(CLSID_TF_InputProcessorProfiles, nullptr,
                              CLSCTX_INPROC_SERVER,
                              IID_ITfInputProcessorProfiles,
                              reinterpret_cast<void**>(&profiles));
    }

    LANGID active_langid = 0;
    GUID active_profile = GUID_NULL;
    HRESULT galp_hr = (profiles != nullptr)
        ? profiles->GetActiveLanguageProfile(
              rospinyin::tip::kClsidRosPinyinTip, &active_langid,
              &active_profile)
        : E_FAIL;
    char profile_text[64] = "";
    guid_text(active_profile, profile_text, sizeof(profile_text));

    int enum_active = -1;
    unsigned enum_total = 0;
    if (profiles != nullptr) {
        IEnumTfLanguageProfiles* iter = nullptr;
        if (SUCCEEDED(profiles->EnumLanguageProfiles(0x0804, &iter)) &&
            iter != nullptr) {
            TF_LANGUAGEPROFILE item;
            ULONG fetched = 0;
            while (iter->Next(1, &item, &fetched) == S_OK && fetched == 1) {
                ++enum_total;
                if (IsEqualGUID(item.clsid,
                                rospinyin::tip::kClsidRosPinyinTip)) {
                    enum_active = item.fActive ? 1 : 0;
                }
            }
            iter->Release();
        }
    }

    rp_h_logf("S9", when,
              "com_ok=%d galp_hr=0x%08lX langid=0x%04X profile=%s ours=%d "
              "enum0804_total=%u enum0804_active=%d",
              com_ok ? 1 : 0, static_cast<unsigned long>(galp_hr),
              static_cast<unsigned>(active_langid), profile_text,
              IsEqualGUID(active_profile,
                          rospinyin::tip::kGuidRosPinyinTipProfile) ? 1 : 0,
              enum_total, enum_active);

    if (profiles != nullptr) profiles->Release();
}

void rp_h_probe_tsf(void) {
    HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    rp_h_logf("TSF", "CoInitializeEx", "hr=0x%08lX",
              static_cast<unsigned long>(hr));
    if (SUCCEEDED(hr) || hr == RPC_E_CHANGED_MODE) g_com_ready = true;
    if (!g_com_ready) {
        rp_h_fail("coinit", "CoInitializeEx failed hr=0x%08lX",
                  static_cast<unsigned long>(hr));
        return;
    }

    // TF_CreateThreadMgr is the entry point every TSF host uses; calling it
    // through GetProcAddress separates "msctf.dll missing the export" from
    // "the export exists but refuses", which are different bugs.
    HMODULE msctf = LoadLibraryW(L"msctf.dll");
    rp_h_logf("TSF", "LoadLibrary(msctf.dll)", "handle=0x%p err=%lu",
              reinterpret_cast<void*>(msctf),
              static_cast<unsigned long>(GetLastError()));
    if (msctf == nullptr) {
        rp_h_fail("msctf_load", "msctf.dll not loadable err=%lu",
                  static_cast<unsigned long>(GetLastError()));
        return;
    }

    typedef HRESULT(WINAPI * CreateThreadMgrFn)(ITfThreadMgr * *pptim);
    CreateThreadMgrFn create = reinterpret_cast<CreateThreadMgrFn>(reinterpret_cast<void*>(
        GetProcAddress(msctf, "TF_CreateThreadMgr")));
    rp_h_logf("TSF", "TF_CreateThreadMgr_export", "found=%d",
              create != nullptr ? 1 : 0);
    if (create == nullptr) {
        rp_h_fail("tf_createthreadmgr", "msctf.dll has no TF_CreateThreadMgr");
        return;
    }

    ITfThreadMgr* thread_mgr = nullptr;
    rp_h_s9_active("before_TF_CreateThreadMgr");
    hr = create(&thread_mgr);
    log_hr("TF_CreateThreadMgr", hr);
    rp_h_s9_active("after_TF_CreateThreadMgr");
    if (FAILED(hr) || thread_mgr == nullptr) {
        rp_h_fail("tf_createthreadmgr", "hr=0x%08lX mgr=%p",
                  static_cast<unsigned long>(hr),
                  reinterpret_cast<void*>(thread_mgr));
        return;
    }

    // Recorded, never asserted: a null focus here can simply mean this window
    // has no document manager (2026-12-09 false negative).
    ITfDocumentMgr* doc_mgr = nullptr;
    hr = thread_mgr->GetFocus(&doc_mgr);
    rp_h_logf("TSF", "GetFocus", "hr=0x%08lX mgr=%p",
              static_cast<unsigned long>(hr), reinterpret_cast<void*>(doc_mgr));
    if (doc_mgr != nullptr) doc_mgr->Release();

    thread_mgr->Release();

    const unsigned in_0409 = probe_profiles(0x0409);
    const unsigned in_0804 = probe_profiles(0x0804);
    // AC5 wants "TIP 已注册且可枚举". An empty enumeration on both lists is a
    // real finding - recorded with the counts that produced it, never as a
    // green run with a silently missing profile.
    if (in_0409 + in_0804 == 0) {
        rp_h_fail("profile_rospinyin",
                  "no profile carries the RosPinyin CLSID (0409=%u 0804=%u)",
                  in_0409, in_0804);
    }
}

// Called twice on purpose: once at INIT (before any key) and once at SUMMARY.
// The TIP DLL is loaded on demand, so the before/after pair is what proves
// "this binary got mapped because of the key we sent".
void rp_h_probe_modules(void) {
    HMODULE modules[512];
    DWORD needed = 0;
    if (!EnumProcessModules(GetCurrentProcess(), modules,
                            sizeof(modules), &needed)) {
        rp_h_fail("enum_modules", "EnumProcessModules failed err=%lu",
                  static_cast<unsigned long>(GetLastError()));
        return;
    }
    const DWORD count = needed / sizeof(HMODULE);
    for (const wchar_t* want : kWatchModules) {
        char name[80];
        WideCharToMultiByte(CP_UTF8, 0, want, -1, name, sizeof(name), nullptr,
                            nullptr);
        bool found = false;
        for (DWORD i = 0; i < count && i < 512; ++i) {
            wchar_t base[MAX_PATH] = L"";
            if (GetModuleBaseNameW(GetCurrentProcess(), modules[i], base,
                                   MAX_PATH) == 0) {
                continue;
            }
            if (_wcsicmp(base, want) == 0) {
                rp_h_logf("MODULE", name, "loaded=1 base=0x%p",
                          reinterpret_cast<void*>(modules[i]));
                found = true;
                break;
            }
        }
        if (!found) rp_h_logf("MODULE", name, "loaded=0 base=0");
    }
}

// ---------------------------------------------------------------- activation
namespace {
ITfThreadMgr* g_tm = nullptr;
ITfDocumentMgr* g_dm = nullptr;
ITfContext* g_ic = nullptr;
int g_tm_active = 0;
}  // namespace

// The platform never activated our profile on its own in the clean-state runs
// (2026-12-14): EnumLanguageProfiles listed us, active stayed 0, the dll was
// never loaded. Rather than guess which process is supposed to call it, call
// the public TSF API here, in the process that owns the EDIT, and log every
// HRESULT. If this succeeds and typing works, the only missing piece is a
// caller -- a platform gap, not a registration defect.
void rp_h_activate_ours(void) {
    HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    const bool com_ok = SUCCEEDED(hr) || hr == RPC_E_CHANGED_MODE;
    rp_h_logf("ACT", "locales", "user=0x%04lX thread=0x%04lX",
              static_cast<unsigned long>(GetUserDefaultLCID()),
              static_cast<unsigned long>(GetThreadLocale()));
    rp_h_logf("ACT", "CoInitializeEx", "hr=0x%08lX",
              static_cast<unsigned long>(hr));
    if (!com_ok) return;

    // add_active_textservice() answers E_UNEXPECTED unless THIS thread owns a
    // ThreadMgr (msctf.cpp:466 TlsGetValue check). The probe's own ThreadMgr is
    // released before we get here, so create one and keep it alive.
    typedef HRESULT(WINAPI * PFN_CreateThreadMgr)(ITfThreadMgr * *pptim);
    HMODULE msctf = LoadLibraryW(L"msctf.dll");
    PFN_CreateThreadMgr create_tm =
        msctf ? reinterpret_cast<PFN_CreateThreadMgr>(
                    GetProcAddress(msctf, "TF_CreateThreadMgr"))
              : nullptr;
    if (create_tm != nullptr && g_tm == nullptr) {
        hr = create_tm(&g_tm);
        rp_h_logf("ACT", "TF_CreateThreadMgr", "hr=0x%08lX ptr=%p",
                  static_cast<unsigned long>(hr),
                  reinterpret_cast<void*>(g_tm));
    }

    // add_active_textservice() instantiates the TIP only when the ThreadMgr is
    // activated (`if (*pActivated > 0) activate_given_ts(...)`, msctf.cpp:528).
    if (g_tm != nullptr && g_tm_active == 0) {
        TfClientId cid = 0;
        hr = g_tm->Activate(&cid);
        rp_h_logf("ACT", "ThreadMgr_Activate", "hr=0x%08lX cid=%lu",
                  static_cast<unsigned long>(hr),
                  static_cast<unsigned long>(cid));
        if (SUCCEEDED(hr)) g_tm_active = 1;
    }

    ITfInputProcessorProfiles* profiles = nullptr;
    hr = CoCreateInstance(CLSID_TF_InputProcessorProfiles, nullptr,
                          CLSCTX_INPROC_SERVER, IID_ITfInputProcessorProfiles,
                          reinterpret_cast<void**>(&profiles));
    rp_h_logf("ACT", "CoCreateInstance", "hr=0x%08lX",
              static_cast<unsigned long>(hr));
    if (profiles == nullptr) return;

    HKL hkl = LoadKeyboardLayoutW(L"00000804", KLF_ACTIVATE);
    rp_h_logf("ACT", "LoadKeyboardLayout", "hkl=0x%08lX err=%lu",
              static_cast<unsigned long>(reinterpret_cast<UINT_PTR>(hkl)),
              static_cast<unsigned long>(GetLastError()));

    // ChangeCurrentLanguage is E_NOTIMPL on this guest build, so the object's
    // m_currentLanguage must already equal 0804 -- it comes from
    // GetUserDefaultLCID(), which is why the user locale has to be Chinese.
    hr = profiles->ChangeCurrentLanguage(0x0804);
    rp_h_logf("ACT", "ChangeCurrentLanguage", "hr=0x%08lX",
              static_cast<unsigned long>(hr));

    hr = profiles->ActivateLanguageProfile(
        rospinyin::tip::kClsidRosPinyinTip, 0x0804,
        rospinyin::tip::kGuidRosPinyinTipProfile);
    rp_h_logf("ACT", "ActivateLanguageProfile", "hr=0x%08lX",
              static_cast<unsigned long>(hr));
    profiles->Release();

    // A document manager + one context is where a TIP actually gets
    // instantiated (ITfTextInputProcessor::Activate) and where keys land.
    if (g_tm != nullptr && g_dm == nullptr) {
        hr = g_tm->CreateDocumentMgr(&g_dm);
        rp_h_logf("ACT", "CreateDocumentMgr", "hr=0x%08lX ptr=%p",
                  static_cast<unsigned long>(hr),
                  reinterpret_cast<void*>(g_dm));
    }
    if (g_dm != nullptr && g_ic == nullptr) {
        TfEditCookie ec = 0;
        hr = g_dm->CreateContext(0, 0, nullptr, &g_ic, &ec);
        rp_h_logf("ACT", "CreateContext", "hr=0x%08lX ptr=%p ec=%lu",
                  static_cast<unsigned long>(hr),
                  reinterpret_cast<void*>(g_ic),
                  static_cast<unsigned long>(ec));
    }
    if (g_tm != nullptr && g_dm != nullptr) {
        hr = g_tm->SetFocus(g_dm);
        rp_h_logf("ACT", "SetFocus", "hr=0x%08lX",
                  static_cast<unsigned long>(hr));
    }

    rp_h_s9_active("after_activate");
    rp_h_probe_modules();
}

// --------------------------------------------------------------- IMM layout
// ImmIsIME() decides in imm32/ime.c:497-511 whether a layout is an IME at all:
//   !IS_IME_HKL(hKL) && (!IS_CICERO_MODE() || IS_CICERO_COMPAT_DISABLED() ||
//                        bTextServiceDisabled)  ->  FALSE ("IME is disabled")
// bTextServiceDisabled is CI_flags & CI_TSFDISABLED, a *sticky per-thread*
// flag that CtfImmTIMActivate sets on four gates and never clears. If it is
// set, the layout is filtered before the loader ever looks at our IME and no
// activation call can bring it back -- so print every input of that decision
// instead of inferring it from a missing character.
namespace {

struct RpImeInfo {
    DWORD dwPrivateDataSize;
    DWORD fdwProperty;
    DWORD fdwConversionCaps;
    DWORD fdwSentenceCaps;
    DWORD fdwUICaps;
    DWORD fdwSCSCaps;
    DWORD fdwSelectCaps;
};

struct RpImeInfoEx {
    HKL hkl;
    RpImeInfo ime_info;
    WCHAR ui_class[16];
    ULONG init_conv_mode;
    int init_open;
    int load_flag;
    DWORD prod_version;
    DWORD ime_win_version;
    WCHAR description[50];
    WCHAR ime_file[80];
    struct {
        int sys_wow64_only : 1;
        int cuas_layer : 1;
    } bits;
};

typedef BOOL(WINAPI* PFN_GetImeInfoEx)(RpImeInfoEx*, int, void*);
typedef BOOL(WINAPI* PFN_IsCiceroEnabled)(void);
typedef BOOL(WINAPI* PFN_IsTfsDisabled)(void);

struct ImmApi {
    PFN_GetImeInfoEx get_info_ex;
    PFN_IsCiceroEnabled cicero_enabled;
    PFN_IsTfsDisabled tfs_disabled;
};

ImmApi& imm_api() {
    static ImmApi api = {};
    static bool loaded = false;
    if (!loaded) {
        loaded = true;
        HMODULE imm = GetModuleHandleW(L"imm32.dll");
        if (imm == nullptr) imm = LoadLibraryW(L"imm32.dll");
        if (imm != nullptr) {
            api.get_info_ex = reinterpret_cast<PFN_GetImeInfoEx>(
                GetProcAddress(imm, "ImmGetImeInfoEx"));
            api.cicero_enabled = reinterpret_cast<PFN_IsCiceroEnabled>(
                GetProcAddress(imm, "CtfImmIsCiceroEnabled"));
            api.tfs_disabled = reinterpret_cast<PFN_IsTfsDisabled>(
                GetProcAddress(imm, "CtfImmIsTextFrameServiceDisabled"));
        }
    }
    return api;
}

void log_layout(HKL hkl, const char* which) {
    ImmApi& api = imm_api();
    WCHAR file[128] = L"";
    WCHAR desc[128] = L"";
    ImmGetIMEFileNameW(hkl, file, 128);
    ImmGetDescriptionW(hkl, desc, 128);

    // ImeInfoExKeyboardLayout = 0 is what Imm32FindOrLoadImeDpi uses; the TFS
    // variant (1) is what ImmIsIME uses, and it applies the TSFDISABLED filter.
    RpImeInfoEx plain = {};
    RpImeInfoEx tfs = {};
    const BOOL plain_ok = (api.get_info_ex != nullptr)
        ? api.get_info_ex(&plain, 0, &hkl) : FALSE;
    const BOOL tfs_ok = (api.get_info_ex != nullptr)
        ? api.get_info_ex(&tfs, 1, &hkl) : FALSE;

    rp_h_logf("LAYOUT", which,
              "hkl=0x%08lX imm_is_ime=%d file=%ls desc=%ls plain_ok=%d "
              "plain_load_flag=%d tfs_ok=%d stored_file=%ls stored_prop=0x%08lX",
              static_cast<unsigned long>(reinterpret_cast<UINT_PTR>(hkl)),
              ImmIsIME(hkl) ? 1 : 0, file, desc, plain_ok ? 1 : 0,
              plain.load_flag, tfs_ok ? 1 : 0, plain.ime_file,
              static_cast<unsigned long>(plain.ime_info.fdwProperty));
}

}  // namespace

// Logs the whole "is this layout usable at all" decision plus the handful of
// in-process gates CtfImmTIMActivate consults, so a FALSE answer is attributed
// to one named input rather than to "TSF does not work".
void rp_h_probe_imm(HWND hwnd) {
    ImmApi& api = imm_api();
    HKL thread_hkl = GetKeyboardLayout(0);
    const int cicero = (api.cicero_enabled != nullptr)
        ? (api.cicero_enabled() ? 1 : 0) : -1;
    const int tfs_disabled = (api.tfs_disabled != nullptr)
        ? (api.tfs_disabled() ? 1 : 0) : -1;
    // CtfImmTIMActivate also bails on AppCompatFlags bit 0x100, but the mingw
    // PEB has no AppCompatFlags member; the layer is applied from this env var,
    // so log the source instead of a wrong-offset read.
    WCHAR layer[128] = L"";
    GetEnvironmentVariableW(L"__COMPAT_LAYER", layer, 128);

    rp_h_logf("LAYOUT", "gates",
              "cicero=%d tfs_disabled=%d compat_layer=%ls",
              cicero, tfs_disabled, layer[0] != 0 ? layer : L"-");

    // msctfime reports fdwProperty=0x0003000A for 0804, which does NOT contain
    // IME_PROP_UNICODE (0x00080000). Imm32InquireIme then takes the ANSI branch
    // (imm32/ime.c:170-176) and rejects the layout when the layout's ANSI code
    // page differs from GetACP(). 0409 reports 0x00090000 (UNICODE set) and so
    // never reaches that test. Print the three real inputs rather than infer
    // them; a mismatch here is an install/region step, not a platform defect.
    {
        CHARSETINFO ci804 = {};
        CHARSETINFO ci409 = {};
        // TCI_SRCLOCALE passes the LCID in the pointer's value, not a buffer.
        DWORD lcid804 = 0x0804;
        DWORD lcid409 = 0x0409;
        const BOOL ok804 = TranslateCharsetInfo(&lcid804, &ci804,
                                               TCI_SRCLOCALE);
        const BOOL ok409 = TranslateCharsetInfo(&lcid409, &ci409,
                                               TCI_SRCLOCALE);
        rp_h_logf("CODES", "acp",
                  "acp=%lu oemcp=%lu cp0804=%lu(ok=%d) cp0409=%lu(ok=%d) "
                  "unicode_bit_0804=%d ansi_branch_ok=%d",
                  static_cast<unsigned long>(GetACP()),
                  static_cast<unsigned long>(GetOEMCP()),
                  static_cast<unsigned long>(ok804 ? ci804.ciACP : 0),
                  ok804 ? 1 : 0,
                  static_cast<unsigned long>(ok409 ? ci409.ciACP : 0),
                  ok409 ? 1 : 0,
                  (0x0003000A & 0x00080000) ? 1 : 0,
                  (!(0x0003000A & 0x00080000) &&
                   ((ok804 ? ci804.ciACP : 0) == GetACP() ||
                    (ok804 ? ci804.ciACP : 0) == CP_ACP)) ? 1 : 0);
    }

    log_layout(thread_hkl, "thread_hkl");
    // The HKL the TIP is registered under; loading it is what a real switch
    // produces, so measure that handle even when it is not the thread's yet.
    HKL lang_hkl = reinterpret_cast<HKL>(
        static_cast<UINT_PTR>(MAKELONG(0x0804, 0x0804)));
    if (reinterpret_cast<UINT_PTR>(lang_hkl) !=
        reinterpret_cast<UINT_PTR>(thread_hkl)) {
        log_layout(lang_hkl, "lang_hkl_0804");
    }

    int count = GetKeyboardLayoutList(0, nullptr);
    if (count > 0) {
        HKL* list = new HKL[count];
        const int got = GetKeyboardLayoutList(count, list);
        char buf[512] = "";
        for (int i = 0; i < got; ++i) {
            char item[64];
            _snprintf_s(item, sizeof(item), _TRUNCATE, "%s0x%08lX%s",
                        i == 0 ? "" : "+",
                        static_cast<unsigned long>(
                            reinterpret_cast<UINT_PTR>(list[i])),
                        ImmIsIME(list[i]) ? "(ime)" : "(plain)");
            strncat_s(buf, sizeof(buf), item, _TRUNCATE);
        }
        rp_h_logf("LAYOUT", "list", "count=%d %s", got, buf);
        // Each entry carries its own latched fLoadFlag; comparing ours with a
        // layout that is known good separates "this entry failed once" from
        // "every entry fails".
        for (int i = 0; i < got; ++i) log_layout(list[i], "list_item");
        delete[] list;
    } else {
        rp_h_logf("LAYOUT", "list", "count=%d", count);
    }

    if (hwnd != nullptr) {
        HWND def_wnd = ImmGetDefaultIMEWnd(hwnd);
        rp_h_logf("LAYOUT", "default_ime_wnd", "hwnd=0x%p",
                  reinterpret_cast<void*>(def_wnd));
        HIMC himc = ImmGetContext(hwnd);
        if (himc != nullptr) {
            DWORD conv = 0, sentence = 0;
            ImmGetConversionStatus(himc, &conv, &sentence);
            rp_h_logf("LAYOUT", "himc",
                      "himc=%p conv=0x%08lX sentence=0x%08lX",
                      reinterpret_cast<void*>(himc),
                      static_cast<unsigned long>(conv),
                      static_cast<unsigned long>(sentence));
            ImmReleaseContext(hwnd, himc);
        } else {
            rp_h_log("LAYOUT", "himc", "himc=0");
        }
        // Re-read after the context exists: this is the point where
        // CreateInputContext may have set TSFDISABLED for good.
        rp_h_logf("LAYOUT", "gates_after_context",
                  "tfs_disabled=%d",
                  (api.tfs_disabled != nullptr)
                      ? (api.tfs_disabled() ? 1 : 0) : -1);
    }
}

// ------------------------------------------------------- IME module readiness
// Imm32LoadIME (imm32/ime.c:196-280) is the one place that decides whether an
// IME module is usable. Two ways it fails:
//   1. LoadLibraryW(system32\<IME File>) fails;
//   2. any export in imetable.h marked optional=FALSE is missing (goto Failed).
// On failure it latches fLoadFlag=1 into the window station's KL entry and
// UserSetImeInfoEx refuses to overwrite a non-zero flag, so the layout stays
// "unloadable" until reboot -- which is why Imm32CreateInputContext never calls
// CtfImmTIMActivate and no TIP can ever activate. Print the export table so the
// failing symbol is named instead of inferred.
namespace {

struct ImeExport {
    const char* name;
    bool optional;
};

const ImeExport kImeExports[] = {
    {"ImeInquire", false},          {"ImeConversionList", false},
    {"ImeRegisterWord", false},     {"ImeUnregisterWord", false},
    {"ImeGetRegisterWordStyle", false}, {"ImeEnumRegisterWord", false},
    {"ImeConfigure", false},        {"ImeDestroy", false},
    {"ImeEscape", false},           {"ImeProcessKey", false},
    {"ImeSelect", false},           {"ImeSetActiveContext", false},
    {"ImeToAsciiEx", false},        {"NotifyIME", false},
    {"ImeSetCompositionString", false}, {"ImeGetImeMenuItems", true},
    {"CtfImeInquireExW", true},     {"CtfImeSelectEx", true},
    {"CtfImeEscapeEx", true},       {"CtfImeGetGuidAtom", true},
    {"CtfImeIsGuidMapEnable", true},
};

}  // namespace

void rp_h_probe_ime_exports(void) {
    WCHAR dir[MAX_PATH] = L"";
    GetSystemDirectoryW(dir, MAX_PATH);
    WCHAR path[MAX_PATH] = L"";
    _snwprintf_s(path, MAX_PATH, _TRUNCATE, L"%ls\\msctfime.ime", dir);

    const DWORD attrs = GetFileAttributesW(path);
    HMODULE mod = LoadLibraryW(path);
    const DWORD load_err = GetLastError();
    rp_h_logf("IME", "load", "path=System32\\msctfime.ime exists=%d handle=%p "
              "err=%lu",
              (attrs != INVALID_FILE_ATTRIBUTES) ? 1 : 0,
              reinterpret_cast<void*>(mod),
              static_cast<unsigned long>(load_err));
    if (mod == nullptr) return;

    char missing[384] = "";
    char present[384] = "";
    for (const ImeExport& e : kImeExports) {
        const FARPROC fn = GetProcAddress(mod, e.name);
        char* dst = (fn != nullptr) ? present : missing;
        const size_t cap = (fn != nullptr) ? sizeof(present) : sizeof(missing);
        if (dst[0] != 0) strncat_s(dst, cap, ",", _TRUNCATE);
        strncat_s(dst, cap, e.name, _TRUNCATE);
        if (fn == nullptr && !e.optional) {
            strncat_s(dst, cap, "!", _TRUNCATE);  // required and missing
        }
    }
    rp_h_logf("IME", "exports_missing", "%s",
              missing[0] != 0 ? missing : "-");
    rp_h_logf("IME", "exports_present", "%s",
              present[0] != 0 ? present : "-");

    // Imm32InquireIme requires exactly S_OK from this call; anything else is
    // what latches fLoadFlag=1. Run it here to see whether the module is
    // loadable *now* (in which case the stored 1 is a stale failure).
    //
    // Two HKLs, because the only input that differs between the working and
    // the failing layout is the language id: msctfime's Inquire() returns a
    // different cap set per language, and one of those groups may be what
    // Imm32InquireIme rejects. 0409 is the known-good control.
    typedef HRESULT(WINAPI * PFN_InquireExW)(RpImeInfo*, LPWSTR, DWORD, HKL);
    PFN_InquireExW inquire_ex = reinterpret_cast<PFN_InquireExW>(
        GetProcAddress(mod, "CtfImeInquireExW"));
    if (inquire_ex == nullptr) {
        rp_h_log("IME", "CtfImeInquireExW", "missing");
        FreeLibrary(mod);
        return;
    }

    // Masks copied symbolically from imm32/ime.c:110-160 (VALID_*_CAPS). A
    // non-zero `bad_*` is exactly the test that makes Imm32InquireIme return
    // FALSE, i.e. the layout gets fLoadFlag=1.
    //
    // The 0x000000xx IME_PROP_* bits and UI_CAP_SOFTKBD are missing from
    // mingw-w64's imm.h (it only ships the 0x000x0000 group), so they are
    // spelled out here with the values imm.h/imm32 use.
#ifndef IME_PROP_END_UNLOAD
#define IME_PROP_END_UNLOAD 0x00000001
#endif
#ifndef IME_PROP_KBD_CHAR_FIRST
#define IME_PROP_KBD_CHAR_FIRST 0x00000002
#endif
#ifndef IME_PROP_IGNORE_UPKEYS
#define IME_PROP_IGNORE_UPKEYS 0x00000004
#endif
#ifndef IME_PROP_NEED_ALTKEY
#define IME_PROP_NEED_ALTKEY 0x00000008
#endif
#ifndef IME_PROP_NO_KEYS_ON_CLOSE
#define IME_PROP_NO_KEYS_ON_CLOSE 0x00000010
#endif
#ifndef IME_PROP_ACCEPT_WIDE_VKEY
#define IME_PROP_ACCEPT_WIDE_VKEY 0x00000020
#endif
#ifndef UI_CAP_SOFTKBD
#define UI_CAP_SOFTKBD 0x00010000
#endif
    const DWORD kValidProp =
        IME_PROP_AT_CARET | IME_PROP_SPECIAL_UI | IME_PROP_CANDLIST_START_FROM_1 |
        IME_PROP_UNICODE | IME_PROP_COMPLETE_ON_UNSELECT | IME_PROP_END_UNLOAD |
        IME_PROP_KBD_CHAR_FIRST | IME_PROP_IGNORE_UPKEYS | IME_PROP_NEED_ALTKEY |
        IME_PROP_NO_KEYS_ON_CLOSE | IME_PROP_ACCEPT_WIDE_VKEY;
    const DWORD kValidConv =
        IME_CMODE_ALPHANUMERIC | IME_CMODE_NATIVE | IME_CMODE_KATAKANA |
        IME_CMODE_LANGUAGE | IME_CMODE_FULLSHAPE | IME_CMODE_ROMAN |
        IME_CMODE_CHARCODE | IME_CMODE_HANJACONVERT | IME_CMODE_SOFTKBD |
        IME_CMODE_NOCONVERSION | IME_CMODE_EUDC | IME_CMODE_SYMBOL |
        IME_CMODE_FIXED;
    const DWORD kValidSmode = IME_SMODE_NONE | IME_SMODE_PLAURALCLAUSE |
                              IME_SMODE_SINGLECONVERT | IME_SMODE_AUTOMATIC |
                              IME_SMODE_PHRASEPREDICT | IME_SMODE_CONVERSATION;
    const DWORD kValidUi = UI_CAP_2700 | UI_CAP_ROT90 | UI_CAP_ROTANY | UI_CAP_SOFTKBD;
    const DWORD kValidScs = SCS_CAP_COMPSTR | SCS_CAP_MAKEREAD | SCS_CAP_SETRECONVERTSTRING;
    const DWORD kValidSelect = SELECT_CAP_CONVERSION | SELECT_CAP_SENTENCE;

    const LANGID kProbeLangs[] = { 0x0804, 0x0409 };
    for (LANGID lang : kProbeLangs) {
        const HKL hkl = reinterpret_cast<HKL>(
            static_cast<UINT_PTR>(MAKELONG(lang, lang)));
        RpImeInfo info = {};
        WCHAR ui_class[64] = {};
        const HRESULT hr = inquire_ex(&info, ui_class, 0, hkl);
        const int cls_len = static_cast<int>(wcslen(ui_class));

        const DWORD bad_prop = info.fdwProperty & ~kValidProp;
        const DWORD bad_conv = info.fdwConversionCaps & ~kValidConv;
        const DWORD bad_smode = info.fdwSentenceCaps & ~kValidSmode;
        const DWORD bad_ui = info.fdwUICaps & ~kValidUi;
        const DWORD bad_scs = info.fdwSCSCaps & ~kValidScs;
        const DWORD bad_select = info.fdwSelectCaps & ~kValidSelect;
        const bool rejected = bad_prop || bad_conv || bad_smode || bad_ui ||
                              bad_scs || bad_select;

        rp_h_logf("IME", "CtfImeInquireExW",
                  "hkl=0x%08lX hr=0x%08lX class=%ls len=%d prop=0x%08lX "
                  "conv=0x%08lX smode=0x%08lX ui=0x%08lX scs=0x%08lX "
                  "select=0x%08lX priv=%lu",
                  static_cast<unsigned long>(reinterpret_cast<UINT_PTR>(hkl)),
                  static_cast<unsigned long>(hr), ui_class, cls_len,
                  static_cast<unsigned long>(info.fdwProperty),
                  static_cast<unsigned long>(info.fdwConversionCaps),
                  static_cast<unsigned long>(info.fdwSentenceCaps),
                  static_cast<unsigned long>(info.fdwUICaps),
                  static_cast<unsigned long>(info.fdwSCSCaps),
                  static_cast<unsigned long>(info.fdwSelectCaps),
                  static_cast<unsigned long>(info.dwPrivateDataSize));
        rp_h_logf("IME", "inquire_caps",
                  "hkl=0x%08lX bad_prop=0x%08lX bad_conv=0x%08lX "
                  "bad_smode=0x%08lX bad_ui=0x%08lX bad_scs=0x%08lX "
                  "bad_select=0x%08lX verdict=%s",
                  static_cast<unsigned long>(reinterpret_cast<UINT_PTR>(hkl)),
                  static_cast<unsigned long>(bad_prop),
                  static_cast<unsigned long>(bad_conv),
                  static_cast<unsigned long>(bad_smode),
                  static_cast<unsigned long>(bad_ui),
                  static_cast<unsigned long>(bad_scs),
                  static_cast<unsigned long>(bad_select),
                  rejected ? "reject" : "ok");

        // Last gate of Imm32InquireIme (ime.c:179): the class name the IME
        // reported must be registered by that same module. A class name longer
        // than wszUIClass[15] is silently truncated by imm32's StringCchCopyW,
        // after which this lookup can only fail -- that is the shape of the
        // historical "name too long => IME never loads" defect.
        WNDCLASSW wc = {};
        SetLastError(0);
        const BOOL cls_ok = GetClassInfoW(mod, ui_class, &wc);
        rp_h_logf("IME", "inquire_class",
                  "hkl=0x%08lX class_info=%d err=%lu fits15=%d",
                  static_cast<unsigned long>(reinterpret_cast<UINT_PTR>(hkl)),
                  cls_ok ? 1 : 0,
                  static_cast<unsigned long>(GetLastError()),
                  (cls_len <= 15) ? 1 : 0);

        // Reproduce what imm32 does with this *same* buffer when the reported
        // fdwProperty lacks IME_PROP_UNICODE: Imm32InquireIme takes the ANSI
        // branch and feeds this wide buffer to MultiByteToWideChar as if it
        // were an ANSI string (ime.c:170-183), so only the first character
        // survives. If no class is registered under that name, the inquire
        // must answer FALSE and the layout is latched fLoadFlag=1.
        if (!(info.fdwProperty & IME_PROP_UNICODE))
        {
            WCHAR as_ansi[64] = {};
            MultiByteToWideChar(CP_ACP, MB_PRECOMPOSED,
                                reinterpret_cast<LPCSTR>(ui_class), -1,
                                as_ansi, _countof(as_ansi));
            WNDCLASSW wc_ansi = {};
            const BOOL ansi_ok = GetClassInfoW(mod, as_ansi, &wc_ansi);
            rp_h_logf("IME", "ansi_branch_class",
                      "hkl=0x%08lX src=%ls kept=%ls class_info=%d",
                      static_cast<unsigned long>(reinterpret_cast<UINT_PTR>(hkl)),
                      ui_class, as_ansi, ansi_ok ? 1 : 0);
        }
    }
    FreeLibrary(mod);
}

// One line per call site: which step flips fLoadFlag from 0 to 1. Measuring at
// every step is what separates "the switch failed" from "window creation did".
void rp_h_probe_flag(const char* when) {
    ImmApi& api = imm_api();
    HKL hkl = reinterpret_cast<HKL>(
        static_cast<UINT_PTR>(MAKELONG(0x0804, 0x0804)));
    RpImeInfoEx info = {};
    const BOOL ok = (api.get_info_ex != nullptr)
        ? api.get_info_ex(&info, 0, &hkl) : FALSE;
    rp_h_logf("FLAG", when, "ok=%d load_flag=%d hkl=0x%08lX thread=0x%08lX",
              ok ? 1 : 0, info.load_flag,
              static_cast<unsigned long>(reinterpret_cast<UINT_PTR>(info.hkl)),
              static_cast<unsigned long>(
                  reinterpret_cast<UINT_PTR>(GetKeyboardLayout(0))));
}

// Warm-up: touch IMM once for the *current* (boot) layout before anything
// switches to the layout under test. Imm32InquireIme answers FALSE when
// IS_IME_HKL(hkl) is false and IS_CICERO_MODE() is false, and that answer is
// latched into the KL entry as fLoadFlag=1 for the rest of the session -- so if
// the first load of a fresh layout happens before the shared globals (gpsi) are
// mapped, the layout is unusable until reboot. This creates a throwaway window
// and takes one input context, which is the documented way to make imm32 load
// its per-process state. rp_h_probe_flag then shows whether the layout under
// test still starts at 0.
void rp_h_warm_globals(void) {
    HWND wnd = CreateWindowExW(0, L"STATIC", L"warm", WS_OVERLAPPED,
                               0, 0, 16, 16, nullptr, nullptr,
                               GetModuleHandleW(nullptr), nullptr);
    rp_h_logf("WARM", "create", "hwnd=%p err=%lu",
              reinterpret_cast<void*>(wnd),
              static_cast<unsigned long>(GetLastError()));
    if (wnd == nullptr) return;
    HIMC himc = ImmGetContext(wnd);
    rp_h_logf("WARM", "ImmGetContext", "himc=%p", reinterpret_cast<void*>(himc));
    if (himc != nullptr) ImmReleaseContext(wnd, himc);
    rp_h_probe_flag("after_warm");
    DestroyWindow(wnd);
}

// TIM (Thread Input Manager) probe.
//
// msctfime's ImeProcessKey returns FALSE while its per-thread TLS has no
// ITfThreadMgr, and that TLS member is only created by the IME's own
// CtfImeCreateThreadMgr export -- which imm32 calls from CtfImmTIMActivate.
// So "TIP loads but every key stays ASCII" is the signature of "the TIM was
// never created". This probe calls the export ourselves and then asks imm32
// what it would do with a key, so the two numbers say whether the TIM is the
// missing piece and whether it can be created at all (S_FALSE = the module was
// told it runs in winlogon).
void rp_h_probe_tim(HWND hwnd) {
    WCHAR name[64] = L"msctfime.ime";
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE,
                      L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\IMM",
                      0, KEY_READ, &key) == ERROR_SUCCESS) {
        DWORD cb = sizeof(name) - sizeof(WCHAR);
        RegQueryValueExW(key, L"IME File", nullptr, nullptr,
                         reinterpret_cast<LPBYTE>(name), &cb);
        RegCloseKey(key);
    }
    name[63] = UNICODE_NULL;
    HMODULE mod = LoadLibraryW(name);
    rp_h_logf("TIM", "load_ime", "name=%ls mod=%p err=%lu", name,
              reinterpret_cast<void*>(mod),
              static_cast<unsigned long>(GetLastError()));
    if (mod == nullptr) return;

    typedef HRESULT(WINAPI * PFN_CreateThreadMgr)(VOID);
    PFN_CreateThreadMgr create = reinterpret_cast<PFN_CreateThreadMgr>(
        GetProcAddress(mod, "CtfImeCreateThreadMgr"));
    if (create == nullptr) {
        rp_h_log("TIM", "create_threadmgr", "missing");
        return;
    }
    const HRESULT hr = create();
    rp_h_logf("TIM", "create_threadmgr", "hr=0x%08lX",
              static_cast<unsigned long>(hr));

    // InitIMMX rewrites every inner failure to E_FAIL, so ask the inner pieces
    // directly. CicProfile::InitProfileInstance starts with this export; if it
    // is missing or fails, the TIM can never be created in this image.
    HMODULE tsf = LoadLibraryW(L"msctf.dll");
    if (tsf != nullptr) {
        typedef HRESULT(WINAPI * PFN_CreateIPP)(void**);
        PFN_CreateIPP create_ipp = reinterpret_cast<PFN_CreateIPP>(
            GetProcAddress(tsf, "TF_CreateInputProcessorProfiles"));
        if (create_ipp == nullptr) {
            rp_h_log("TIM", "TF_CreateInputProcessorProfiles", "missing");
        } else {
            void* ipp = nullptr;
            const HRESULT hr_ipp = create_ipp(&ipp);
            rp_h_logf("TIM", "TF_CreateInputProcessorProfiles",
                      "hr=0x%08lX ptr=%p",
                      static_cast<unsigned long>(hr_ipp), ipp);
            if (ipp != nullptr) {
                reinterpret_cast<IUnknown*>(ipp)->Release();
            }
        }
        // Last gate inside InitIMMX: InitDisplayAttrbuteLib -> this export.
        typedef HRESULT(WINAPI * PFN_CreateDAM)(void**);
        PFN_CreateDAM create_dam = reinterpret_cast<PFN_CreateDAM>(
            GetProcAddress(tsf, "TF_CreateDisplayAttributeMgr"));
        if (create_dam == nullptr) {
            rp_h_log("TIM", "TF_CreateDisplayAttributeMgr", "missing");
        } else {
            void* dam = nullptr;
            const HRESULT hr_dam = create_dam(&dam);
            rp_h_logf("TIM", "TF_CreateDisplayAttributeMgr",
                      "hr=0x%08lX ptr=%p",
                      static_cast<unsigned long>(hr_dam), dam);
            if (dam != nullptr) {
                reinterpret_cast<IUnknown*>(dam)->Release();
            }
        }
    }

    // What imm32 does with a plain 'N' now: IPHK_PROCESSBYIME (0x2) means the
    // IME accepted the key and user32 will turn it into VK_PROCESSKEY.
    typedef DWORD(WINAPI * PFN_ImmProcessKey)(HWND, HKL, UINT, LPARAM, DWORD);
    HMODULE imm = GetModuleHandleW(L"imm32.dll");
    PFN_ImmProcessKey process_key = nullptr;
    if (imm != nullptr) {
        process_key = reinterpret_cast<PFN_ImmProcessKey>(
            GetProcAddress(imm, "ImmProcessKey"));
    }
    if (process_key == nullptr) {
        imm = LoadLibraryW(L"imm32.dll");
        if (imm != nullptr) {
            process_key = reinterpret_cast<PFN_ImmProcessKey>(
                GetProcAddress(imm, "ImmProcessKey"));
        }
    }
    if (process_key == nullptr) {
        rp_h_log("TIM", "ImmProcessKey", "missing");
        return;
    }
    const LPARAM lparam = static_cast<LPARAM>(
        (static_cast<DWORD>(MapVirtualKeyW('N', MAPVK_VK_TO_VSC)) << 16) | 1);
    const DWORD ret = process_key(hwnd, GetKeyboardLayout(0), 'N', lparam,
                                  0xFFFFFFFFu);
    rp_h_logf("TIM", "ImmProcessKey",
              "ret=0x%lX process_by_ime=%d hotkey=%d",
              static_cast<unsigned long>(ret), (ret & 0x2) ? 1 : 0,
              (ret & 0x1) ? 1 : 0);
}
