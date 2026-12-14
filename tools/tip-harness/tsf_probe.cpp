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
