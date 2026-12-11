// RosPinyin TIP harness - IMM32 side observation (WM_IME_*, ImmGetContext, GCS_*)
// SPDX-License-Identifier: MIT
//
// Why this exists: in Notepad the only visible fact is the final character.
// Everything that decides that character is invisible there - whether the key
// arrived, whether IMM32 handed out an input context, whether msctfime started
// a composition, and whether the composition string ever became a result
// string. This module subclasses the real EDIT control and records that
// sequence, so a missing character can be attributed to a specific step
// instead of being reported as "IME does not work".
//
// LiberNT context (2026-12-11): the platform has no TSF client of its own -
// riched20 and notepad are pure IMM32 (ImmGetContext + WM_IME_*), and the only
// TSF entry point is the msctfime bridge behind those messages. That is why
// this observation layer is IMM32 and not ITextStoreACP: subclassing the edit
// control observes exactly the interface the real applications use.
//
// Shared entry points are declared here rather than in a header because the
// S1 manifest fixed the harness at eleven files; see harness_log.cpp.

#include <windows.h>

#include <cstddef>
#include <cstdio>
#include <cstring>
#include <cwchar>

// harness_log.cpp
void rp_h_log(const char* tag, const char* key, const char* value);
void rp_h_logf(const char* tag, const char* key, const char* fmt, ...);
void rp_h_fail(const char* step, const char* fmt, ...);

namespace {

WNDPROC g_prev = nullptr;
HWND g_edit = nullptr;
unsigned g_ime_msgs = 0;
unsigned g_keydowns = 0;
unsigned g_chars = 0;
unsigned g_himc_nonnull = 0;
unsigned g_result_strs = 0;

// GCS_* bits that matter for "did the composition become text".
struct GcsFlag {
    DWORD bit;
    const char* name;
};
const GcsFlag kGcsFlags[] = {
    {0x0008, "COMPSTR"},   {0x0010, "COMPATTR"},  {0x0020, "COMPCLAUSE"},
    {0x0080, "CURSORPOS"}, {0x0100, "DELTASTART"}, {0x0200, "RESULTREADSTR"},
    {0x0400, "RESULTREADCLAUSE"}, {0x0800, "RESULTSTR"}, {0x1000, "RESULTCLAUSE"},
};

void flags_to_text(DWORD flags, char* out, size_t cap) {
    out[0] = 0;
    for (const GcsFlag& f : kGcsFlags) {
        if ((flags & f.bit) == 0) continue;
        if (out[0] != 0) strncat(out, "+", cap - strlen(out) - 1);
        strncat(out, f.name, cap - strlen(out) - 1);
    }
    if (out[0] == 0) strncat(out, "0", cap - 1);
}

void utf8(const wchar_t* w, char* out, int cap) {
    if (w == nullptr || cap <= 0) {
        if (cap > 0) out[0] = 0;
        return;
    }
    int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, out, cap, nullptr, nullptr);
    if (n <= 0) out[0] = 0;
}

// ImmGetContext must be called on the window's own thread; the window procedure
// runs there, so this is the only safe place for it.
void log_context(HWND hwnd, const char* where) {
    HIMC himc = ImmGetContext(hwnd);
    if (himc == nullptr) {
        rp_h_log("IMM32", where, "himc=0");
        return;
    }
    ++g_himc_nonnull;
    DWORD conv = 0, sentence = 0;
    BOOL open = ImmGetOpenStatus(himc);
    ImmGetConversionStatus(himc, &conv, &sentence);
    rp_h_logf("IMM32", where,
              "himc=%p open=%d conv=0x%08lX sentence=0x%08lX",
              reinterpret_cast<void*>(himc), open ? 1 : 0,
              static_cast<unsigned long>(conv),
              static_cast<unsigned long>(sentence));
    ImmReleaseContext(hwnd, himc);
}

void log_composition(HWND hwnd, LPARAM lParam) {
    char names[128];
    flags_to_text(static_cast<DWORD>(lParam), names, sizeof(names));
    HIMC himc = ImmGetContext(hwnd);
    wchar_t comp[128] = L"";
    long comp_len = 0;
    if (himc != nullptr) {
        comp_len = ImmGetCompositionStringW(himc, GCS_COMPSTR, comp,
                                            sizeof(comp) - sizeof(wchar_t));
        ImmReleaseContext(hwnd, himc);
    }
    if (comp_len < 0) comp_len = 0;
    comp[comp_len / static_cast<long>(sizeof(wchar_t))] = 0;
    char text[400];
    utf8(comp, text, sizeof(text));
    rp_h_logf("IMM32", "WM_IME_COMPOSITION", "gcs=%s comp_len=%ld comp=%s",
              names, comp_len / static_cast<long>(sizeof(wchar_t)),
              text[0] ? text : "-");
    if ((lParam & GCS_RESULTSTR) != 0) ++g_result_strs;
}

LRESULT CALLBACK watch_proc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_IME_SETCONTEXT:
        ++g_ime_msgs;
        rp_h_logf("IMM32", "WM_IME_SETCONTEXT", "active=%d lParam=0x%08lX",
                  wParam ? 1 : 0, static_cast<unsigned long>(lParam));
        break;
    case WM_IME_STARTCOMPOSITION:
        ++g_ime_msgs;
        rp_h_log("IMM32", "WM_IME_STARTCOMPOSITION", "start");
        log_context(hwnd, "STARTCOMPOSITION_context");
        break;
    case WM_IME_COMPOSITION:
        ++g_ime_msgs;
        log_composition(hwnd, lParam);
        break;
    case WM_IME_ENDCOMPOSITION:
        ++g_ime_msgs;
        rp_h_log("IMM32", "WM_IME_ENDCOMPOSITION", "end");
        break;
    case WM_IME_SELECT:
        ++g_ime_msgs;
        rp_h_logf("IMM32", "WM_IME_SELECT", "ime=%d", wParam ? 1 : 0);
        break;
    case WM_IME_NOTIFY:
        ++g_ime_msgs;
        rp_h_logf("IMM32", "WM_IME_NOTIFY", "cmd=0x%04lX",
                  static_cast<unsigned long>(wParam));
        break;
    case WM_KEYDOWN:
    case WM_SYSKEYDOWN:
        ++g_keydowns;
        rp_h_logf("KEY", "WM_KEYDOWN", "vk=0x%02lX scan=0x%02lX msg=0x%04X",
                  static_cast<unsigned long>(wParam),
                  static_cast<unsigned long>((lParam >> 16) & 0xFF), msg);
        break;
    case WM_CHAR:
        ++g_chars;
        rp_h_logf("KEY", "WM_CHAR", "ch=0x%04lX",
                  static_cast<unsigned long>(wParam));
        break;
    default:
        break;
    }
    return CallWindowProcW(g_prev, hwnd, msg, wParam, lParam);
}

}  // namespace

// Chain to the original procedure: the control must keep working normally,
// otherwise the observation would be of a different control than Notepad's.
void rp_h_watch_install(HWND hwnd) {
    g_edit = hwnd;
    g_prev = reinterpret_cast<WNDPROC>(
        SetWindowLongPtrW(hwnd, GWLP_WNDPROC,
                          reinterpret_cast<LONG_PTR>(watch_proc)));
    if (g_prev == nullptr) {
        rp_h_fail("watch_install", "SetWindowLongPtr(GWLP_WNDPROC) failed err=%lu",
                  static_cast<unsigned long>(GetLastError()));
        return;
    }
    rp_h_logf("INIT", "watch_installed", "edit=%p", reinterpret_cast<void*>(hwnd));
    log_context(hwnd, "ImmGetContext");
}

void rp_h_watch_report(void) {
    rp_h_logf("SUMMARY", "ime_msgs", "%u", g_ime_msgs);
    rp_h_logf("SUMMARY", "keydowns", "%u", g_keydowns);
    rp_h_logf("SUMMARY", "chars", "%u", g_chars);
    rp_h_logf("SUMMARY", "himc_nonnull", "%u", g_himc_nonnull);
    rp_h_logf("SUMMARY", "result_strs", "%u", g_result_strs);
}

// ------------------------------------------------------------------ env dump
namespace {

bool reg_dword(HKEY root, const wchar_t* sub, const wchar_t* name,
               DWORD* out) {
    HKEY key = nullptr;
    if (RegOpenKeyExW(root, sub, 0, KEY_READ, &key) != ERROR_SUCCESS) {
        return false;
    }
    DWORD value = 0;
    DWORD type = 0;
    DWORD cb = sizeof(value);
    LONG rc = RegQueryValueExW(key, name, nullptr, &type,
                               reinterpret_cast<LPBYTE>(&value), &cb);
    RegCloseKey(key);
    if (rc != ERROR_SUCCESS || type != REG_DWORD) return false;
    *out = value;
    return true;
}

// Returns "<missing>" when the value or the key is absent: "absent" and "0" are
// different facts for AC2, and collapsing them would hide the bug.
void reg_string(HKEY root, const wchar_t* sub, const wchar_t* name,
                char* out, size_t cap) {
    HKEY key = nullptr;
    if (RegOpenKeyExW(root, sub, 0, KEY_READ, &key) != ERROR_SUCCESS) {
        strncpy(out, "<no-key>", cap - 1);
        out[cap - 1] = 0;
        return;
    }
    wchar_t value[260] = L"";
    DWORD type = 0;
    DWORD cb = sizeof(value) - sizeof(wchar_t);
    LONG rc = RegQueryValueExW(key, name, nullptr, &type,
                               reinterpret_cast<LPBYTE>(value), &cb);
    RegCloseKey(key);
    if (rc != ERROR_SUCCESS) {
        strncpy(out, "<missing>", cap - 1);
        out[cap - 1] = 0;
        return;
    }
    utf8(value, out, static_cast<int>(cap));
    if (out[0] == 0) strncpy(out, "<empty>", cap - 1);
}

}  // namespace

// AC1/AC2 face: Cicero mode, CUAS, and the IME file the layout actually
// resolves to. All four are runtime state read from the running guest, never
// assumptions from the source tree.
void rp_h_dump_env(void) {
    HMODULE imm32 = GetModuleHandleW(L"imm32.dll");
    if (imm32 == nullptr) imm32 = LoadLibraryW(L"imm32.dll");
    rp_h_logf("IMM32", "imm32", "loaded=%d", imm32 != nullptr ? 1 : 0);

    if (imm32 != nullptr) {
        typedef BOOL(WINAPI * CiceroFn)(VOID);
        CiceroFn is_cicero = reinterpret_cast<CiceroFn>(reinterpret_cast<void*>(
            GetProcAddress(imm32, "CtfImmIsCiceroEnabled")));
        rp_h_logf("IMM32", "CtfImmIsCiceroEnabled",
                  "export=%d value=%d", is_cicero != nullptr ? 1 : 0,
                  (is_cicero != nullptr && is_cicero()) ? 1 : 0);
        typedef BOOL(WINAPI * TfsDisabledFn)(VOID);
        TfsDisabledFn tfs_disabled = reinterpret_cast<TfsDisabledFn>(reinterpret_cast<void*>(
            GetProcAddress(imm32, "CtfImmIsTextFrameServiceDisabled")));
        rp_h_logf("IMM32", "CtfImmIsTextFrameServiceDisabled",
                  "export=%d value=%d", tfs_disabled != nullptr ? 1 : 0,
                  (tfs_disabled != nullptr && tfs_disabled()) ? 1 : 0);
    }

    // Imm32IsCUASEnabledInRegistry() reads exactly this value; without it the
    // platform sets CI_TSFDISABLED and every TSF path is skipped before the
    // bridge is ever reached.
    DWORD cuas = 0;
    if (reg_dword(HKEY_LOCAL_MACHINE, L"Software\\Microsoft\\CTF\\SystemShared",
                  L"CUAS", &cuas)) {
        rp_h_logf("IMM32", "CUAS", "%lu", static_cast<unsigned long>(cuas));
    } else {
        rp_h_log("IMM32", "CUAS", "<missing>");
    }

    // ImmLoadLayout chooses its key by IS_CICERO_MODE(): the CurrentVersion\IMM
    // key in Cicero mode, Keyboard Layouts\<HKL> otherwise. Reading the wrong
    // one is what made the previous round believe "the config route is
    // disproved", so both are printed with their exact source path.
    char ime_file[260];
    reg_string(HKEY_LOCAL_MACHINE,
               L"Software\\Microsoft\\Windows NT\\CurrentVersion\\IMM",
               L"IME File", ime_file, sizeof(ime_file));
    rp_h_logf("IMM32", "IMM\\IME File", "%s", ime_file);

    HKL hkl = GetKeyboardLayout(0);
    rp_h_logf("IMM32", "GetKeyboardLayout", "hkl=0x%08lX is_ime=%d",
              static_cast<unsigned long>(reinterpret_cast<ULONG_PTR>(hkl)),
              ImmIsIME(hkl) ? 1 : 0);

    wchar_t layout_key[128];
    swprintf(layout_key, 128,
             L"System\\CurrentControlSet\\Control\\Keyboard Layouts\\%08lX",
             static_cast<unsigned long>(reinterpret_cast<ULONG_PTR>(hkl)));
    layout_key[127] = 0;
    char layout_ime[260];
    reg_string(HKEY_LOCAL_MACHINE, layout_key, L"Ime File", layout_ime,
               sizeof(layout_ime));
    rp_h_logf("IMM32", "Layout\\Ime File", "%s", layout_ime);

    wchar_t ime_name[260] = L"";
    UINT n = ImmGetIMEFileNameW(hkl, ime_name, 260);
    char name_utf8[260];
    utf8(ime_name, name_utf8, sizeof(name_utf8));
    rp_h_logf("IMM32", "ImmGetIMEFileName", "len=%u name=%s", n,
              name_utf8[0] ? name_utf8 : "-");

    // AC2's literal assertion: what does ImmLoadLayout hand back for 0x04090409?
    // The layout is IMEINFOEX from the platform's own header, reproduced field
    // by field because the platform header is not part of this repository and
    // the field order (not the total size) is what the caller must honour.
    if (imm32 != nullptr) {
        typedef BOOL(WINAPI * LoadLayoutFn)(HKL, void*);
        LoadLayoutFn load_layout = reinterpret_cast<LoadLayoutFn>(reinterpret_cast<void*>(
            GetProcAddress(imm32, "ImmLoadLayout")));
        struct ImeInfoExProbe {
            HKL hkl;
            DWORD ime_info[7];              // IMEINFO
            wchar_t wsz_uiclass[16];
            ULONG fdw_init_conv_mode;
            INT f_init_open;
            INT f_load_flag;
            DWORD dw_prod_version;
            DWORD dw_ime_win_version;
            wchar_t wsz_ime_description[50];
            wchar_t wsz_ime_file[80];
            INT flags;                      // fSysWow64Only:fCUASLayer
            // ImmLoadLayout takes no buffer length: it writes as much as the
            // platform's own IMEINFOEX says. A platform whose wszImeFile is
            // wider than 80 wchar therefore writes past this struct into the
            // caller's stack, and the file name read back afterwards is
            // corrupted -- but still looks like a plausible observation. The
            // padding absorbs any such overflow up to MAX_PATH, and the two
            // asserts below keep the field order honest.
            BYTE pad[1024];
        };
        static_assert(sizeof(((ImeInfoExProbe*)nullptr)->wsz_ime_file) ==
                          80 * sizeof(wchar_t),
                      "wsz_ime_file no longer matches the IMEINFOEX definition "
                      "this probe reproduces");
        static_assert(offsetof(ImeInfoExProbe, wsz_ime_file) < 256,
                      "wsz_ime_file sits unexpectedly far into the struct; the "
                      "field list above has drifted");
        static_assert(sizeof(ImeInfoExProbe) >=
                          offsetof(ImeInfoExProbe, wsz_ime_file) +
                              260 * sizeof(wchar_t),
                      "pad[] must cover a platform whose wszImeFile is MAX_PATH");
        if (load_layout != nullptr) {
            ImeInfoExProbe probe;
            ZeroMemory(&probe, sizeof(probe));
            BOOL ok = load_layout(reinterpret_cast<HKL>(0x04090409), &probe);
            // Copy a bounded slice before converting: if the platform filled the
            // whole 80 wchar field there is no terminator inside it, and the
            // conversion must not be the thing that discovers that.
            wchar_t file_copy[81] = L"";
            wcsncpy(file_copy, probe.wsz_ime_file, 80);
            file_copy[80] = 0;
            char file_utf8[260];
            utf8(file_copy, file_utf8, sizeof(file_utf8));
            rp_h_logf("IMM32", "ImmLoadLayout(0x04090409)",
                      "ok=%d file=%s size=%u file_off=%u", ok ? 1 : 0,
                      file_utf8[0] ? file_utf8 : "-",
                      static_cast<unsigned>(sizeof(probe)),
                      static_cast<unsigned>(offsetof(ImeInfoExProbe,
                                                     wsz_ime_file)));
        } else {
            rp_h_log("IMM32", "ImmLoadLayout(0x04090409)", "export=0");
        }
    }
}
