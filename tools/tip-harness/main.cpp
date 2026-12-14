// RosPinyin TIP harness - host program (real EDIT control + SendInput + log)
// SPDX-License-Identifier: MIT
//
// Why this exists: Notepad was the acceptance surface for T0 and it only ever
// shows the final character. When the character is missing there is nothing to
// read: no key arrival, no input context, no composition, no TSF activation.
// This host puts a *real* Win32 EDIT control in front of the same IMM32/TSF
// path and records every layer on the way, so a failure can be attributed to a
// step instead of being reported as "the IME does not work".
//
// Two hard rules, both from the owner's boundary (K13):
//   - the characters must land in a real control (user32 EDIT + GetWindowTextW);
//     a self-implemented ITextStoreACP would only prove that we can fake it;
//   - keys must be injected with SendInput, i.e. the same path as typing.
//     PostMessage(WM_KEYDOWN) would prove nothing about the input queue.
//
// Usage:
//   rospinyin-tip-harness.exe [--keys <list>] [--script <file>] [--log <path>]
//                             [--json <path>] [--timeout <ms>]
//                             [--layout <hex id, e.g. 0804>] [--dump-env]
//
// --layout exists because the TIP registers under 0804 while this guest's
// default thread layout is 0409; without the switch no amount of typing can
// reach an 0804 input processor.
//
// Exit codes: 0 = no FAIL recorded, 1 = FAIL recorded, 2 = bad arguments or the
// window/EDIT could not be created.
//
// Shared entry points are declared here rather than in a header because the S1
// manifest fixed the harness at eleven files; see harness_log.cpp.

#include <windows.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cwchar>

// harness_log.cpp
void rp_h_open_log(const wchar_t* path);
const wchar_t* rp_h_log_path(void);
void rp_h_log(const char* tag, const char* key, const char* value);
void rp_h_logf(const char* tag, const char* key, const char* fmt, ...);
void rp_h_fail(const char* step, const char* fmt, ...);
int rp_h_fail_count(void);
void rp_h_close_log(void);

// imm32_watch.cpp
void rp_h_watch_install(HWND hwnd);
void rp_h_watch_report(void);
void rp_h_dump_env(void);

// tsf_probe.cpp
void rp_h_probe_tsf(void);
void rp_h_probe_modules(void);
void rp_h_s9_active(const char* when);
void rp_h_activate_ours(void);
void rp_h_probe_imm(HWND hwnd);
void rp_h_probe_ime_exports(void);
void rp_h_probe_flag(const char* when);
void rp_h_warm_globals(void);
void rp_h_probe_tim(HWND hwnd);

namespace {

HWND g_edit = nullptr;
DWORD g_budget_ms = 15000;
DWORD g_started = 0;
bool g_timed_out = false;
bool g_activate = false;
bool g_warm = false;
bool g_tim = false;

wchar_t g_keys[512] = L"";
wchar_t g_script[MAX_PATH] = L"";
wchar_t g_json[MAX_PATH] = L"";
wchar_t g_layout[16] = L"";
unsigned g_keys_sent = 0;

void utf8(const wchar_t* w, char* out, int cap) {
    if (w == nullptr || cap <= 0) {
        if (cap > 0) out[0] = 0;
        return;
    }
    int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, out, cap, nullptr, nullptr);
    if (n <= 0) out[0] = 0;
}

// One pump that every wait goes through, so the timeout budget is enforced in a
// single place and no path can hang the guest run forever.
bool pump_ms(DWORD ms) {
    const DWORD end = GetTickCount() + ms;
    for (;;) {
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        if (g_budget_ms != 0 && GetTickCount() - g_started > g_budget_ms) {
            if (!g_timed_out) {
                g_timed_out = true;
                rp_h_fail("timeout", "budget %lu ms exceeded",
                          static_cast<unsigned long>(g_budget_ms));
            }
            return false;
        }
        if (GetTickCount() >= end) return true;
        Sleep(5);
    }
}

// The TIP registers under 0804, and LiberNT's activate_default_textservice
// resolves find_user_input_method(<language of this thread's HKL>). A host that
// stays on 0409 therefore cannot reach an 0804 TIP no matter how many keys it
// sends -- the 2026-12-10 Mozc probe showed the switch itself is enough
// (ActivateKeyboardLayout(0x08040804) -> profile listed). This is what a
// Chinese application does implicitly by running under its own input layout.
void apply_layout(void) {
    if (g_layout[0] == 0) return;
    wchar_t id[16] = L"";
    wcsncpy(id, g_layout, 15);
    // LoadKeyboardLayout takes the eight-digit id; accept "804"/"0804" too.
    // Zero padding is assembled by hand: wide printf's %0*d/%ls agreement
    // differs between msvcrt and the C standard, and a wrong specifier here
    // would silently produce the wrong layout id.
    if (wcslen(id) < 8) {
        const size_t n = wcslen(id);
        wchar_t padded[16] = L"00000000";
        wcscpy(padded + (8 - n), id);
        padded[8] = 0;
        wcsncpy(id, padded, 15);
    }
    HKL loaded = LoadKeyboardLayoutW(id, KLF_ACTIVATE);
    const DWORD load_err = GetLastError();
    HKL activated = nullptr;
    DWORD act_err = 0;
    if (loaded != nullptr) {
        activated = ActivateKeyboardLayout(loaded, 0);
        act_err = GetLastError();
    }
    rp_h_logf("HKL", "LoadKeyboardLayout", "id=%ls hkl=%p err=%lu", id,
              reinterpret_cast<void*>(loaded),
              static_cast<unsigned long>(load_err));
    rp_h_logf("HKL", "ActivateKeyboardLayout", "ret=%p now=0x%08lX err=%lu",
              reinterpret_cast<void*>(activated),
              static_cast<unsigned long>(
                  reinterpret_cast<UINT_PTR>(GetKeyboardLayout(0))),
              static_cast<unsigned long>(act_err));
    if (loaded == nullptr) {
        rp_h_fail("layout", "cannot load layout %ls err=%lu", id,
                  static_cast<unsigned long>(load_err));
    }
}

void log_edit_text(const char* key) {
    const int len = GetWindowTextLengthW(g_edit);
    wchar_t* buf = new wchar_t[len + 1];
    buf[0] = 0;
    if (len > 0) GetWindowTextW(g_edit, buf, len + 1);
    char text[400];
    utf8(buf, text, sizeof(text));
    rp_h_logf("TEXT", key, "len=%d text=%s", len, text[0] ? text : "-");
    delete[] buf;
}

// ---------------------------------------------------------------- key tokens
struct KeyStep {
    WORD vk;
    bool down;
};

bool vk_for_name(const wchar_t* name, WORD* vk) {
    struct Named {
        const wchar_t* name;
        WORD vk;
    };
    static const Named kNames[] = {
        {L"enter", VK_RETURN},   {L"ret", VK_RETURN},      {L"tab", VK_TAB},
        {L"space", VK_SPACE},    {L"esc", VK_ESCAPE},      {L"escape", VK_ESCAPE},
        {L"back", VK_BACK},      {L"backspace", VK_BACK},  {L"del", VK_DELETE},
        {L"delete", VK_DELETE},  {L"left", VK_LEFT},       {L"right", VK_RIGHT},
        {L"up", VK_UP},          {L"down", VK_DOWN},       {L"home", VK_HOME},
        {L"end", VK_END},
    };
    for (const Named& n : kNames) {
        if (_wcsicmp(name, n.name) == 0) {
            *vk = n.vk;
            return true;
        }
    }
    if (name[0] != 0 && name[1] == 0) {
        SHORT scan = VkKeyScanW(name[0]);
        if (scan == -1) return false;
        *vk = static_cast<WORD>(scan & 0xFF);
        return true;
    }
    return false;
}

// "a" / "Shift+a" / "ctrl+Enter". Modifiers are explicit because SendInput has
// no notion of a shifted character: an upper-case letter that the caller did
// not ask to shift is still sent with Shift, matching what typing would do.
bool build_token(const wchar_t* token, KeyStep* steps, int* count) {
    wchar_t copy[64];
    wcsncpy(copy, token, 63);
    copy[63] = 0;
    bool want_shift = false, want_ctrl = false, want_alt = false;

    wchar_t* parts[8] = {nullptr};
    int n = 0;
    wchar_t* ctx = nullptr;
    for (wchar_t* p = wcstok(copy, L"+", &ctx); p != nullptr && n < 8;
         p = wcstok(nullptr, L"+", &ctx)) {
        parts[n++] = p;
    }
    if (n == 0) return false;
    for (int i = 0; i < n - 1; ++i) {
        if (_wcsicmp(parts[i], L"shift") == 0) want_shift = true;
        else if (_wcsicmp(parts[i], L"ctrl") == 0) want_ctrl = true;
        else if (_wcsicmp(parts[i], L"alt") == 0) want_alt = true;
        else return false;
    }

    WORD vk = 0;
    if (!vk_for_name(parts[n - 1], &vk)) return false;
    if (parts[n - 1][0] != 0 && parts[n - 1][1] == 0) {
        SHORT scan = VkKeyScanW(parts[n - 1][0]);
        if (scan != -1 && (scan & 0x100) != 0 && !want_shift) want_shift = true;
    }

    int k = 0;
    if (want_shift) steps[k++] = {VK_SHIFT, true};
    if (want_ctrl) steps[k++] = {VK_CONTROL, true};
    if (want_alt) steps[k++] = {VK_MENU, true};
    steps[k++] = {vk, true};
    steps[k++] = {vk, false};
    if (want_alt) steps[k++] = {VK_MENU, false};
    if (want_ctrl) steps[k++] = {VK_CONTROL, false};
    if (want_shift) steps[k++] = {VK_SHIFT, false};
    *count = k;
    return true;
}

bool send_token(const wchar_t* token) {
    KeyStep steps[10];
    int n = 0;
    char name[80];
    utf8(token, name, sizeof(name));
    if (!build_token(token, steps, &n)) {
        rp_h_fail("key_token", "unparsable key token '%s'", name);
        return false;
    }
    INPUT inputs[10];
    ZeroMemory(inputs, sizeof(inputs));
    for (int i = 0; i < n; ++i) {
        inputs[i].type = INPUT_KEYBOARD;
        inputs[i].ki.wVk = steps[i].vk;
        inputs[i].ki.dwFlags = steps[i].down ? 0 : KEYEVENTF_KEYUP;
    }
    UINT sent = SendInput(static_cast<UINT>(n), inputs, sizeof(INPUT));
    rp_h_logf("KEY", "SendInput", "token=%s events=%d ret=%u", name, n, sent);
    if (sent != static_cast<UINT>(n)) {
        // 0 here means the input queue refused the whole batch (UIPI, focus or
        // session mismatch) - that is a finding about the guest, not a bug in
        // the key mapping, so it is recorded with the error code.
        rp_h_fail("sendinput", "token=%s sent=%u/%d err=%lu", name, sent, n,
                  static_cast<unsigned long>(GetLastError()));
        return false;
    }
    ++g_keys_sent;
    return true;
}

void run_keys(void) {
    if (g_keys[0] == 0) return;
    wchar_t copy[512];
    wcsncpy(copy, g_keys, 511);
    copy[511] = 0;
    wchar_t* ctx = nullptr;
    for (wchar_t* p = wcstok(copy, L",", &ctx); p != nullptr;
         p = wcstok(nullptr, L",", &ctx)) {
        while (*p == L' ') ++p;
        if (*p == 0) continue;
        send_token(p);
        pump_ms(120);
        log_edit_text("after_key");
    }
}

// Reads a key list from a file: one token per line, '#' starts a comment. The
// guest run cannot pass long command lines reliably (injection drops the first
// character), so the script file is the robust channel.
bool load_script(const wchar_t* path) {
    FILE* f = _wfopen(path, L"rb");
    if (f == nullptr) {
        rp_h_fail("script", "cannot open script err=%lu",
                  static_cast<unsigned long>(GetLastError()));
        return false;
    }
    char line[256];
    while (std::fgets(line, sizeof(line), f) != nullptr) {
        char* hash = std::strchr(line, '#');
        if (hash != nullptr) *hash = 0;
        for (char* p = line; *p != 0; ++p) {
            if (*p == '\r' || *p == '\n') {
                *p = 0;
                break;
            }
        }
        if (line[0] == 0) continue;
        wchar_t wide[128];
        wide[0] = 0;
        // A file edited on a Chinese Windows carries GBK bytes in its comments;
        // MultiByteToWideChar then returns 0 and leaves `wide` untouched, so
        // wcslen would walk uninitialised stack. Record the line and skip it.
        int wide_len = MultiByteToWideChar(CP_UTF8, 0, line, -1, wide, 128);
        if (wide_len <= 0) {
            rp_h_fail("script", "line is not valid UTF-8, skipped: %s", line);
            continue;
        }
        wide[127] = 0;
        // The comma and the token must be checked together *before* either is
        // appended: concatenating the comma first wrote one wchar past
        // g_keys[512] whenever --keys was already full.
        const size_t need = wcslen(g_keys) + wcslen(wide) + 2;
        if (need >= 512) {
            rp_h_fail("script", "key list full at %u chars, dropped rest: %ls",
                      static_cast<unsigned>(wcslen(g_keys)), wide);
            break;
        }
        if (g_keys[0] != 0) wcscat(g_keys, L",");
        wcscat(g_keys, wide);
    }
    std::fclose(f);
    return true;
}

// ------------------------------------------------------------------- window
LRESULT CALLBACK frame_proc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_SIZE:
        if (g_edit != nullptr) {
            MoveWindow(g_edit, 8, 8, LOWORD(lParam) - 16, HIWORD(lParam) - 16,
                       TRUE);
        }
        return 0;
    case WM_SETFOCUS:
        if (g_edit != nullptr) SetFocus(g_edit);
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    default:
        break;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

bool create_window(HINSTANCE inst, HWND* frame_out) {
    WNDCLASSEXW wc;
    ZeroMemory(&wc, sizeof(wc));
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = frame_proc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32513));  // IDC_IBEAM
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
    wc.lpszClassName = L"RosPinyinTipHarness";
    if (RegisterClassExW(&wc) == 0 &&
        GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        rp_h_fail("register_class", "RegisterClassExW err=%lu",
                  static_cast<unsigned long>(GetLastError()));
        return false;
    }

    HWND frame = CreateWindowExW(WS_EX_CLIENTEDGE, wc.lpszClassName,
                                 L"RosPinyin TIP harness", WS_OVERLAPPEDWINDOW,
                                 CW_USEDEFAULT, CW_USEDEFAULT, 640, 240, nullptr,
                                 nullptr, inst, nullptr);
    if (frame == nullptr) {
        rp_h_fail("create_window", "CreateWindowExW err=%lu",
                  static_cast<unsigned long>(GetLastError()));
        return false;
    }

    // A real EDIT control, not a custom buffer: AC6's characters must be read
    // back with GetWindowTextW exactly like an application's text would be.
    g_edit = CreateWindowExW(0, L"EDIT", L"",
                             WS_CHILD | WS_VISIBLE | WS_BORDER | WS_VSCROLL |
                                 ES_LEFT | ES_MULTILINE | ES_AUTOVSCROLL,
                             8, 8, 620, 180, frame, nullptr, inst, nullptr);
    if (g_edit == nullptr) {
        rp_h_fail("create_edit", "CreateWindowExW(EDIT) err=%lu",
                  static_cast<unsigned long>(GetLastError()));
        DestroyWindow(frame);
        return false;
    }
    SendMessageW(g_edit, WM_SETFONT,
                 reinterpret_cast<WPARAM>(GetStockObject(DEFAULT_GUI_FONT)),
                 TRUE);

    ShowWindow(frame, SW_SHOWNORMAL);
    UpdateWindow(frame);
    SetForegroundWindow(frame);
    SetFocus(g_edit);
    rp_h_logf("INIT", "windows", "frame=%p edit=%p",
              reinterpret_cast<void*>(frame), reinterpret_cast<void*>(g_edit));
    *frame_out = frame;
    return true;
}

// ---------------------------------------------------------------- JSON output
void json_escape(const char* in, char* out, size_t cap) {
    size_t o = 0;
    for (size_t i = 0; in[i] != 0 && o + 7 < cap; ++i) {
        unsigned char c = static_cast<unsigned char>(in[i]);
        if (c == '"' || c == '\\') {
            out[o++] = '\\';
            out[o++] = static_cast<char>(c);
        } else if (c < 0x20) {
            o += static_cast<size_t>(
                std::snprintf(out + o, cap - o, "\\u%04X", c));
        } else {
            out[o++] = static_cast<char>(c);
        }
    }
    out[o] = 0;
}

void write_json(int exit_code, int len_before) {
    if (g_json[0] == 0) return;
    FILE* f = _wfopen(g_json, L"wb");
    if (f == nullptr) {
        rp_h_fail("json", "cannot write json err=%lu",
                  static_cast<unsigned long>(GetLastError()));
        return;
    }

    const int len = (g_edit != nullptr) ? GetWindowTextLengthW(g_edit) : 0;
    wchar_t* buf = new wchar_t[len + 1];
    buf[0] = 0;
    if (len > 0) GetWindowTextW(g_edit, buf, len + 1);
    char text[400];
    utf8(buf, text, sizeof(text));
    delete[] buf;

    char text_json[900];
    json_escape(text, text_json, sizeof(text_json));
    char keys[600];
    utf8(g_keys, keys, sizeof(keys));
    char keys_json[1600];
    json_escape(keys, keys_json, sizeof(keys_json));
    char log_path[520];
    utf8(rp_h_log_path(), log_path, sizeof(log_path));
    char log_json[1200];
    json_escape(log_path, log_json, sizeof(log_json));

    std::fprintf(f,
                 "{\n"
                 "  \"keys\": \"%s\",\n"
                 "  \"keys_sent\": %u,\n"
                 "  \"edit_len_before\": %d,\n"
                 "  \"edit_len_after\": %d,\n"
                 "  \"text\": \"%s\",\n"
                 "  \"fails\": %d,\n"
                 "  \"timed_out\": %s,\n"
                 "  \"exit_code\": %d,\n"
                 "  \"log\": \"%s\"\n"
                 "}\n",
                 keys_json, g_keys_sent, len_before, len, text_json,
                 rp_h_fail_count(), g_timed_out ? "true" : "false", exit_code,
                 log_json);
    std::fclose(f);
}

void usage(void) {
    std::fwprintf(stderr,
                  L"rospinyin-tip-harness.exe [--keys <list>] [--script <file>]\n"
                  L"    [--log <path>] [--json <path>] [--timeout <ms>]\n"
                  L"    [--layout <hex id, e.g. 0804>] [--dump-env]\n");
}

}  // namespace

int wWinMain(HINSTANCE inst, HINSTANCE, PWSTR, int) {
    g_started = GetTickCount();

    int argc = 0;
    wchar_t** argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    bool dump_env = false;
    const wchar_t* log_path = nullptr;
    for (int i = 1; argv != nullptr && i < argc; ++i) {
        const wchar_t* a = argv[i];
        const bool more = (i + 1 < argc);
        if (_wcsicmp(a, L"--keys") == 0 && more) {
            wcsncpy(g_keys, argv[++i], 511);
            g_keys[511] = 0;
        } else if (_wcsicmp(a, L"--script") == 0 && more) {
            wcsncpy(g_script, argv[++i], MAX_PATH - 1);
        } else if (_wcsicmp(a, L"--log") == 0 && more) {
            log_path = argv[++i];
        } else if (_wcsicmp(a, L"--json") == 0 && more) {
            wcsncpy(g_json, argv[++i], MAX_PATH - 1);
        } else if (_wcsicmp(a, L"--timeout") == 0 && more) {
            g_budget_ms = static_cast<DWORD>(_wtoi(argv[++i]));
        } else if (_wcsicmp(a, L"--layout") == 0 && more) {
            wcsncpy(g_layout, argv[++i], 15);
            g_layout[15] = 0;
        } else if (_wcsicmp(a, L"--warm") == 0) {
            g_warm = true;
        } else if (_wcsicmp(a, L"--tim") == 0) {
            g_tim = true;
        } else if (_wcsicmp(a, L"--activate") == 0) {
            g_activate = true;
        } else if (_wcsicmp(a, L"--dump-env") == 0) {
            dump_env = true;
        } else if (_wcsicmp(a, L"--help") == 0 || _wcsicmp(a, L"-h") == 0) {
            usage();
            return 0;
        } else {
            std::fwprintf(stderr, L"unknown argument: %ls\n", a);
            usage();
            return 2;
        }
    }
    if (argv != nullptr) LocalFree(argv);

    rp_h_open_log(log_path);
    rp_h_logf("INIT", "harness", "start pid=%lu",
              static_cast<unsigned long>(GetCurrentProcessId()));

    // S9 point 0: the process start, before any apply_layout / window /
    // ImmGetContext. If active is already 1 here, the flip happened before
    // this host did anything (i.e. the registry/SortOrder decides it, not the
    // in-process call chain) -- that distinguishes "pre-existing state" from
    // "a call inside this process did it".
    rp_h_s9_active("at_process_start");
    // Nothing has been called yet: if tfs_disabled is already 1 here, the
    // filter was set before this process touched TSF at all.
    rp_h_probe_imm(nullptr);
    if (g_warm) rp_h_warm_globals();
    rp_h_probe_ime_exports();

    if (g_script[0] != 0 && !load_script(g_script)) {
        rp_h_close_log();
        return 2;
    }

    // --dump-env is the AC1/AC2 face: it answers "what does this guest believe"
    // without creating a window, so it can run before the GUI stack is trusted.
    if (dump_env) {
        rp_h_dump_env();
        rp_h_probe_modules();
        rp_h_logf("SUMMARY", "mode", "dump-env");
        rp_h_logf("SUMMARY", "fail", "%d", rp_h_fail_count());
        write_json(rp_h_fail_count() == 0 ? 0 : 1, 0);
        rp_h_close_log();
        return rp_h_fail_count() == 0 ? 0 : 1;
    }

    HWND frame = nullptr;
    // Layout before the window: ImmGetContext (inside watch_install) is what
    // makes LiberNT call CtfImmTIMActivate, and that call resolves the TIP from
    // the *thread* layout. Switching afterwards would have already missed it.
    // Point 0.5: the flag of the layout under test *before* this process loads
    // it. 0 means the session has not latched a failure yet, so a later 1 is
    // this load's own verdict; 1 means some earlier process already failed and
    // nothing in this session can recover.
    rp_h_probe_flag("before_first_apply_layout");
    apply_layout();
    rp_h_s9_active("after_first_apply_layout");
    rp_h_probe_flag("after_first_apply_layout");
    if (!create_window(inst, &frame)) {
        write_json(2, 0);
        rp_h_close_log();
        return 2;
    }
    rp_h_s9_active("after_create_window");
    rp_h_probe_flag("after_create_window");

    // Layout again after the window exists: creating a window makes LiberNT
    // re-activate the desktop layout for this thread (observed: the switch reads
    // back 0x08040804, the check right after create_window 0x04090409). Focus is
    // taken first and the switch is the last thing before ImmGetContext, so the
    // key dispatch really runs under 0804.
    if (g_edit != nullptr) SetFocus(g_edit);
    pump_ms(300);  // let the window manager settle focus before measuring
    const int len_before = GetWindowTextLengthW(g_edit);
    log_edit_text("before_keys");
    rp_h_logf("INIT", "edit_len_before", "%d", len_before);

    apply_layout();
    rp_h_s9_active("after_second_apply_layout");
    rp_h_logf("HKL", "GetKeyboardLayout", "hkl=0x%08lX requested=%ls",
              static_cast<unsigned long>(
                  reinterpret_cast<UINT_PTR>(GetKeyboardLayout(0))),
              g_layout[0] != 0 ? g_layout : L"-");
    // S9: bracket ImmGetContext (inside watch_install) with active probes.
    // Order on this guest is watch_install -> probe_tsf, so the four S9 points
    // fall as: before/after ImmGetContext, then before/after CreateThreadMgr.
    rp_h_s9_active("before_ImmGetContext");
    rp_h_probe_flag("before_ImmGetContext");
    // Activate BEFORE the IMM context exists: msctfime builds its IME context
    // from the TIPs that are active at InitIMMX time; activating afterwards
    // leaves the bridge with a context that ignores us (measured 2026-12-14:
    // dll loaded, but ime_msgs=0 and keys stayed ASCII).
    if (g_activate) rp_h_activate_ours();
    rp_h_watch_install(g_edit);
    rp_h_s9_active("after_ImmGetContext");
    rp_h_probe_flag("after_ImmGetContext");
    // Same decision points, now with a real EDIT/HIMC in hand.
    rp_h_probe_imm(g_edit);
    if (g_tim) rp_h_probe_tim(g_edit);
    rp_h_probe_tsf();
    rp_h_probe_modules();

    run_keys();
    pump_ms(200);  // give the composition a chance to commit before reading

    log_edit_text("after_keys");
    rp_h_watch_report();
    rp_h_probe_modules();

    const int len_after = GetWindowTextLengthW(g_edit);
    rp_h_logf("SUMMARY", "edit_len_before", "%d", len_before);
    rp_h_logf("SUMMARY", "edit_len_after", "%d", len_after);
    rp_h_logf("SUMMARY", "keys_sent", "%u", g_keys_sent);
    rp_h_logf("SUMMARY", "fail", "%d", rp_h_fail_count());

    const int exit_code = rp_h_fail_count() == 0 ? 0 : 1;
    write_json(exit_code, len_before);
    rp_h_close_log();

    DestroyWindow(frame);
    return exit_code;
}
