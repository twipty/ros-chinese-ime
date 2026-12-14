// ginject.cpp - tiny keyboard/mouse injection server for test guests.
// SPDX-License-Identifier: MIT
//
// This is a TEST TOOL, not a product component. It runs inside the guest and
// exposes a line-oriented TCP control channel so the host can inject keys and
// clicks with the native Win32 input stack (SendInput/mouse_event) instead of
// synthesizing QEMU/VNC key events from outside the GUI session.
//
// Why a guest-side agent:
//   - QMP/VNC injection is affected by focus, first-character loss and key
//     table differences (2026-12-08/14 lessons). Inside the guest, SendInput
//     goes through exactly the same window messages a real keyboard produces.
//   - Screenshots/timing/verification can be answered from inside the guest
//     (FG/SCREEN replies) without a second protocol.
//
// Two transport modes:
//   --connect HOST:PORT   guest dials a host listener (QEMU user networking
//                         reaches 10.0.2.2:<port> without any hostfwd or VM
//                         restart). This is the default deployment path.
//   --port N              guest listens on 0.0.0.0:N; the host needs a QEMU
//                         hostfwd rule to reach it.
//
// Wire protocol: one UTF-8 command per line, one reply per line.
//   HELLO|ginject/1.0|<arch>|<pid>
//   OK|<payload>      ERR|<message>
// See README.md in this directory for the command table and security notes.

#include <winsock2.h>  // must precede windows.h on MinGW (winsock2 overlay)
#include <ws2tcpip.h>
#include <windows.h>

#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace {

constexpr const char* kVersion = "ginject/1.0";
constexpr int kDefaultPort = 6623;
constexpr DWORD kDefaultDelayMs = 25;
constexpr size_t kMaxLine = 8192;

std::string g_log_path;
DWORD g_delay_ms = kDefaultDelayMs;
//Window that had focus when the service started (the cmd that launched it).
// RESTORE gives it back before the host injects cleanup commands, so those
// commands cannot land in the application under test.
HWND g_startup_hwnd = nullptr;
// Last window found by FINDWIN/FINDCHILD or returned by EXEC. Lets a script
// chain FINDWIN Notepad -> FINDCHILD Edit -> READHWND without hard-coding
// handles, which differ on every run (and did on 6080, 2026-12-15).
HWND g_last_hwnd = nullptr;

void log_line(const char* what, const std::string& text) {
    if (g_log_path.empty()) return;
    FILE* f = std::fopen(g_log_path.c_str(), "a");
    if (!f) return;
    SYSTEMTIME t;
    GetLocalTime(&t);
    std::fprintf(f, "%04d-%02d-%02d %02d:%02d:%02d.%03d %s %s\n",
                 t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond,
                 t.wMilliseconds, what, text.c_str());
    std::fclose(f);
}

std::string utf16_to_utf8(const std::wstring& in) {
    if (in.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, in.data(), static_cast<int>(in.size()),
                                nullptr, 0, nullptr, nullptr);
    if (n <= 0) return {};
    std::string out(static_cast<size_t>(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, in.data(), static_cast<int>(in.size()),
                        &out[0], n, nullptr, nullptr);
    return out;
}

std::vector<std::string> split_ws(const std::string& line) {
    std::vector<std::string> out;
    size_t i = 0;
    while (i < line.size()) {
        while (i < line.size() && std::isspace(static_cast<unsigned char>(line[i]))) ++i;
        size_t start = i;
        while (i < line.size() && !std::isspace(static_cast<unsigned char>(line[i]))) ++i;
        if (i > start) out.push_back(line.substr(start, i - start));
    }
    return out;
}

// The wire format uses '|' as a field separator, so a window title containing
// one must not be able to forge extra fields.
std::string escape_field(std::string s) {
    for (char& c : s) if (c == '|' || c == '\n' || c == '\r') c = '/';
    return s;
}

// READ keeps backslash and pipe verbatim (they are the characters under test)
// and only escapes line breaks, which would otherwise split the reply.
std::string escape_line(std::string s) {
    std::string out;
    for (char c : s) {
        if (c == '\r') out += "\\r";
        else if (c == '\n') out += "\\n";
        else out.push_back(c);
    }
    return out;
}

// GUI-subsystem build: there is no console to parse argv for us. Tokenize the
// ANSI command line here (quotes are honoured; no escaping layers are needed
// because the deployment bat controls every argument).
std::vector<std::string> command_line_args() {
    std::vector<std::string> out;
    const char* p = GetCommandLineA();
    bool in_quotes = false;
    std::string cur;
    if (!p) return out;
    // Skip argv[0].
    for (; *p; ++p) {
        if (*p == '"') { in_quotes = !in_quotes; continue; }
        if (!in_quotes && (*p == ' ' || *p == '\t')) break;
        cur.push_back(*p);
    }
    cur.clear();
    for (; *p; ++p) {
        if (*p == '"') { in_quotes = !in_quotes; continue; }
        if (!in_quotes && (*p == ' ' || *p == '\t')) {
            if (!cur.empty()) out.push_back(cur);
            cur.clear();
            continue;
        }
        cur.push_back(*p);
    }
    if (!cur.empty()) out.push_back(cur);
    return out;
}

std::string upper(std::string s) {
    for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

bool parse_u32(const std::string& s, unsigned long& out) {
    if (s.empty()) return false;
    int base = 10;
    size_t at = 0;
    if (s.size() > 2 && s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) {
        base = 16;
        at = 2;
    }
    char* end = nullptr;
    unsigned long v = std::strtoul(s.c_str() + at, &end, base);
    if (end == s.c_str() + at || *end != '\0') return false;
    out = v;
    return true;
}

// Key names use the guest's own VK table, so the host does not need a copy of
// the guest keyboard layout. Single characters are resolved with VkKeyScanA,
// which also tells us which modifiers the guest layout requires.
bool key_to_vk(const std::string& token, WORD& vk, DWORD& mods) {
    mods = 0;
    const std::string n = upper(token);
    struct Entry { const char* name; WORD vk; };
    static const Entry kNames[] = {
        {"ENTER", VK_RETURN}, {"RET", VK_RETURN}, {"RETURN", VK_RETURN},
        {"ESC", VK_ESCAPE}, {"ESCAPE", VK_ESCAPE},
        {"TAB", VK_TAB}, {"SPACE", VK_SPACE}, {"SPC", VK_SPACE},
        {"BACK", VK_BACK}, {"BACKSPACE", VK_BACK}, {"BS", VK_BACK},
        {"DEL", VK_DELETE}, {"DELETE", VK_DELETE}, {"INS", VK_INSERT},
        {"INSERT", VK_INSERT}, {"HOME", VK_HOME}, {"END", VK_END},
        {"PGUP", VK_PRIOR}, {"PGDN", VK_NEXT},
        {"UP", VK_UP}, {"DOWN", VK_DOWN}, {"LEFT", VK_LEFT}, {"RIGHT", VK_RIGHT},
        {"SHIFT", VK_SHIFT}, {"LSHIFT", VK_LSHIFT}, {"RSHIFT", VK_RSHIFT},
        {"CTRL", VK_CONTROL}, {"CONTROL", VK_CONTROL},
        {"LCTRL", VK_LCONTROL}, {"RCTRL", VK_RCONTROL},
        {"ALT", VK_MENU}, {"LALT", VK_LMENU}, {"RALT", VK_RMENU},
        {"WIN", VK_LWIN}, {"CAPS", VK_CAPITAL}, {"PAUSE", VK_PAUSE},
        {"PRINT", VK_SNAPSHOT}, {"APPS", VK_APPS},
    };
    for (const Entry& e : kNames) {
        if (n == e.name) { vk = e.vk; return true; }
    }
    if (n.size() == 2 && n[0] == 'F' && n[1] >= '1' && n[1] <= '9') {
        vk = static_cast<WORD>(VK_F1 + (n[1] - '1'));
        return true;
    }
    if (n.size() == 3 && n[0] == 'F' && n[1] == '1' && n[2] >= '0' && n[2] <= '2') {
        vk = static_cast<WORD>(VK_F10 + (n[2] - '0'));
        return true;
    }
    // A bare digit is the CHARACTER '1' (VK 0x31), not VK 0x01. Raw VK values
    // must carry an explicit 0x prefix, otherwise Shift+1 lands as ':' -- the
    // exact key-loss/skew class this tool exists to rule out (2026-12-14).
    const bool hex_vk = token.size() > 2 && token[0] == '0' &&
                        (token[1] == 'x' || token[1] == 'X');
    if (hex_vk) {
        unsigned long v = 0;
        if (parse_u32(token, v) && v > 0 && v <= 0xFF) {
            vk = static_cast<WORD>(v);
            return true;
        }
    }
    if (token.size() == 1) {
        short scanned = VkKeyScanA(static_cast<char>(token[0]));
        if (scanned == -1) return false;
        vk = static_cast<WORD>(scanned & 0xFF);
        int shift = (scanned >> 8) & 0xFF;
        if (shift & 1) mods |= VK_SHIFT;
        if (shift & 2) mods |= VK_CONTROL;
        if (shift & 4) mods |= VK_MENU;
        return true;
    }
    if (!hex_vk) {
        unsigned long v = 0;
        if (parse_u32(token, v) && v > 0 && v <= 0xFF) {
            vk = static_cast<WORD>(v);
            return true;
        }
    }
    return false;
}

bool send_key_event(WORD vk, bool up, DWORD extra_flags = 0) {
    INPUT in{};
    in.type = INPUT_KEYBOARD;
    in.ki.wVk = vk;
    // Pure VK injection: filling wScan as well made LiberNT's keyboard stack
    // skew Shift+digit to '0' (2026-12-14). wVk alone is unambiguous.
    in.ki.wScan = 0;
    in.ki.dwFlags = (up ? KEYEVENTF_KEYUP : 0) | extra_flags;
    return SendInput(1, &in, sizeof(in)) == 1;
}

bool send_unicode_event(wchar_t unit, bool up) {
    INPUT in{};
    in.type = INPUT_KEYBOARD;
    in.ki.wVk = 0;
    in.ki.wScan = static_cast<WORD>(unit);
    in.ki.dwFlags = KEYEVENTF_UNICODE | (up ? KEYEVENTF_KEYUP : 0);
    return SendInput(1, &in, sizeof(in)) == 1;
}

void beat() { if (g_delay_ms) Sleep(g_delay_ms); }

bool inject_key(const std::string& token) {
    WORD vk = 0;
    DWORD mods = 0;
    if (!key_to_vk(token, vk, mods)) return false;
    if (mods & VK_SHIFT) send_key_event(VK_SHIFT, false);
    if (mods & VK_CONTROL) send_key_event(VK_CONTROL, false);
    if (mods & VK_MENU) send_key_event(VK_MENU, false);
    beat();
    send_key_event(vk, false);
    beat();
    send_key_event(vk, true);
    beat();
    if (mods & VK_MENU) send_key_event(VK_MENU, true);
    if (mods & VK_CONTROL) send_key_event(VK_CONTROL, true);
    if (mods & VK_SHIFT) send_key_event(VK_SHIFT, true);
    return true;
}

// TYPE payload is UTF-8 bytes; decode once into UTF-16 and inject each unit.
bool inject_text(const std::string& utf8) {
    int n = MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()),
                                nullptr, 0);
    if (n <= 0) return false;
    std::vector<wchar_t> wide(static_cast<size_t>(n), 0);
    MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()),
                        wide.data(), n);
    for (wchar_t unit : wide) {
        // KEYEVENTF_UNICODE is the exact path a real IME-independent text
        // insertion uses. Fall back to the layout scan when the guest does not
        // implement it (observed on some ReactOS builds).
        if (!send_unicode_event(unit, false)) {
            WORD vk = 0;
            DWORD mods = 0;
            if (!key_to_vk(std::string(1, static_cast<char>(unit & 0xFF)), vk, mods)) {
                return false;
            }
            if (mods & VK_SHIFT) send_key_event(VK_SHIFT, false);
            if (mods & VK_CONTROL) send_key_event(VK_CONTROL, false);
            if (mods & VK_MENU) send_key_event(VK_MENU, false);
            send_key_event(vk, false);
            send_key_event(vk, true);
            if (mods & VK_MENU) send_key_event(VK_MENU, true);
            if (mods & VK_CONTROL) send_key_event(VK_CONTROL, true);
            if (mods & VK_SHIFT) send_key_event(VK_SHIFT, true);
        } else {
            beat();
            send_unicode_event(unit, true);
        }
        beat();
    }
    return true;
}

// Write text straight into the parent console's input queue. Neither SendInput
// path survives this guest: KEYEVENTF_UNICODE never reaches conhost, and the
// scancode path drops every Shift-modified character (2026-12-15, build
// 20261209-4b393a4: "echo ABC:123 xyz_test" arrived as "echo   xyztest").
// WriteConsoleInputW is the console's own API, so every UTF-16 unit lands
// verbatim — including CJK, which no Latin layout can produce from a keyboard.
bool write_console_input(const std::wstring& text, bool enter) {
    FreeConsole();
    if (!AttachConsole(ATTACH_PARENT_PROCESS)) return false;
    HANDLE h = GetStdHandle(STD_INPUT_HANDLE);
    bool ok = false;
    if (h != INVALID_HANDLE_VALUE && h != nullptr) {
        std::vector<INPUT_RECORD> recs;
        recs.reserve(text.size() + 1);
        auto push = [&recs](wchar_t ch, WORD vk) {
            INPUT_RECORD r{};
            r.EventType = KEY_EVENT;
            r.Event.KeyEvent.bKeyDown = TRUE;
            r.Event.KeyEvent.wRepeatCount = 1;
            r.Event.KeyEvent.wVirtualKeyCode = vk;
            r.Event.KeyEvent.uChar.UnicodeChar = ch;
            recs.push_back(r);
        };
        for (wchar_t w : text) push(w, w == L' ' ? VK_SPACE : 0);
        if (enter) push(L'\r', VK_RETURN);
        DWORD written = 0;
        ok = WriteConsoleInputW(h, recs.data(),
                                static_cast<DWORD>(recs.size()), &written);
    }
    FreeConsole();
    return ok;
}

bool utf8_to_wide(const std::string& utf8, std::wstring& out) {
    int n = MultiByteToWideChar(CP_UTF8, 0, utf8.data(),
                                static_cast<int>(utf8.size()), nullptr, 0);
    if (n <= 0) return false;
    out.assign(static_cast<size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()),
                        out.data(), n);
    return true;
}

// Scancode variant: wVk=0 + KEYEVENTF_SCANCODE, the exact shape a real keyboard
// (and QEMU's own sendkey) produces. Needed on the Dec build: with wVk only,
// every Shift-modified character (A-Z, ':', '!') disappeared while unmodified
// ones landed, so the modifier never engaged in the keyboard stack.
bool send_scan_event(WORD vk, bool up) {
    INPUT in{};
    in.type = INPUT_KEYBOARD;
    in.ki.wVk = 0;
    in.ki.wScan = static_cast<WORD>(MapVirtualKeyA(vk, MAPVK_VK_TO_VSC));
    in.ki.dwFlags = KEYEVENTF_SCANCODE | (up ? KEYEVENTF_KEYUP : 0);
    return SendInput(1, &in, sizeof(in)) == 1;
}

// TYPEKS: per-character keyboard scan. The console only accepts scancode input
// on LiberNT — KEYEVENTF_UNICODE is queued by SendInput (so the old TYPE
// reported success) but never reaches conhost: 2026-12-15 on build
// 20261209-4b393a4 every TYPE character vanished while KEY ret landed, leaving
// a column of empty prompts. ASCII only; a wide char has no VK on a Latin
// layout, so refuse rather than silently drop it.
bool inject_text_keystrokes(const std::string& utf8) {
    int n = MultiByteToWideChar(CP_UTF8, 0, utf8.data(),
                                static_cast<int>(utf8.size()), nullptr, 0);
    if (n <= 0) return false;
    std::vector<wchar_t> wide(static_cast<size_t>(n), 0);
    MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()),
                        wide.data(), n);
    for (wchar_t unit : wide) {
        if (unit < 0x20 || unit > 0x7E) return false;
        WORD vk = 0;
        DWORD mods = 0;
        if (!key_to_vk(std::string(1, static_cast<char>(unit)), vk, mods)) return false;
        if (mods & VK_SHIFT) send_scan_event(VK_SHIFT, false);
        if (mods & VK_CONTROL) send_scan_event(VK_CONTROL, false);
        if (mods & VK_MENU) send_scan_event(VK_MENU, false);
        beat();
        send_scan_event(vk, false);
        beat();
        send_scan_event(vk, true);
        beat();
        if (mods & VK_MENU) send_scan_event(VK_MENU, true);
        if (mods & VK_CONTROL) send_scan_event(VK_CONTROL, true);
        if (mods & VK_SHIFT) send_scan_event(VK_SHIFT, true);
        beat();
    }
    return true;
}

bool inject_mouse_move(long x, long y) {
    const int w = GetSystemMetrics(SM_CXSCREEN);
    const int h = GetSystemMetrics(SM_CYSCREEN);
    if (w <= 0 || h <= 0) return false;
    INPUT in{};
    in.type = INPUT_MOUSE;
    in.mi.dwFlags = MOUSEEVENTF_MOVE | MOUSEEVENTF_ABSOLUTE;
    in.mi.dx = static_cast<DWORD>(x * 65535L / (w - 1));
    in.mi.dy = static_cast<DWORD>(y * 65535L / (h - 1));
    return SendInput(1, &in, sizeof(in)) == 1;
}

bool inject_click(const std::string& which) {
    const std::string n = upper(which.empty() ? "left" : which);
    DWORD down = 0, up = 0;
    if (n == "LEFT" || n == "L") { down = MOUSEEVENTF_LEFTDOWN; up = MOUSEEVENTF_LEFTUP; }
    else if (n == "RIGHT" || n == "R") { down = MOUSEEVENTF_RIGHTDOWN; up = MOUSEEVENTF_RIGHTUP; }
    else if (n == "MIDDLE" || n == "M") { down = MOUSEEVENTF_MIDDLEDOWN; up = MOUSEEVENTF_MIDDLEUP; }
    else if (n == "X1") { down = MOUSEEVENTF_XDOWN; up = MOUSEEVENTF_XUP; }
    else if (n == "X2") { down = MOUSEEVENTF_XDOWN; up = MOUSEEVENTF_XUP; }
    else return false;
    INPUT in{};
    in.type = INPUT_MOUSE;
    in.mi.dwFlags = down;
    SendInput(1, &in, sizeof(in));
    beat();
    in.mi.dwFlags = up;
    SendInput(1, &in, sizeof(in));
    return true;
}

// Read the text of the foreground focus control without screenshots. Used to
// verify "did that backslash / Shift combo actually land" byte-for-byte.
// WM_GETTEXT works on the Notepad EDIT child across processes on the same
// desktop; SendMessageTimeout avoids hanging the service if the app is stuck.
bool read_focus_text(std::string& out) {
    out.clear();
    GUITHREADINFO gti{};
    gti.cbSize = sizeof(gti);
    if (!GetGUIThreadInfo(0, &gti) || !gti.hwndFocus) return false;
    const size_t cap = 8192;
    std::wstring buf(cap, L'\0');
    LRESULT n = SendMessageTimeoutW(gti.hwndFocus, WM_GETTEXT,
                                    static_cast<WPARAM>(cap),
                                    reinterpret_cast<LPARAM>(buf.data()),
                                    SMTO_ABORTIFHUNG, 1000, nullptr);
    if (n <= 0) return false;
    buf.resize(static_cast<size_t>(n));
    out = utf16_to_utf8(buf);
    return true;
}

// ReactOS ships no clipboard round-trip for READ (Ctrl+A/Ctrl+C leaves the
// clipboard unchanged, observed on 6080 2026-12-15), so fall back to reading
// the first EDIT/RichEdit descendant of the foreground window. Depth is
// capped: Notepad nests two levels, deeper trees are not worth walking.
HWND find_edit_descendant(HWND parent, int depth) {
    if (!parent || depth > 4) return nullptr;
    static const char* kClasses[] = {"Edit", "RichEdit20W", "RichEdit20A",
                                     "RichEdit50W", "RichEdit"};
    for (const char* cls : kClasses) {
        if (HWND h = FindWindowExA(parent, nullptr, cls, nullptr)) return h;
    }
    for (HWND child = FindWindowExA(parent, nullptr, nullptr, nullptr);
         child; child = FindWindowExA(parent, child, nullptr, nullptr)) {
        if (HWND h = find_edit_descendant(child, depth + 1)) return h;
    }
    return nullptr;
}

bool read_clipboard_text(std::string& out) {
    out.clear();
    if (!OpenClipboard(nullptr)) return false;
    HANDLE h = GetClipboardData(CF_UNICODETEXT);
    if (!h) { CloseClipboard(); return false; }
    wchar_t* p = static_cast<wchar_t*>(GlobalLock(h));
    if (p) out = utf16_to_utf8(p);
    GlobalUnlock(h);
    CloseClipboard();
    return true;
}

// Attach to a process's console and read its screen buffer (the scrollback
// text of cmd.exe). This is the only way to get "what the console shows";
// the console window's WM_GETTEXT returns nothing useful. A process can be
// attached to at most one console, so FreeConsole() first to be re-entrant.
// rows=0 means the visible window, rows=N means the last N buffer lines.
bool read_console_buffer(DWORD pid, int rows, std::string& out) {
    out.clear();
    if (pid == 0) return false;
    if (pid != GetCurrentProcessId()) {
        FreeConsole();  // detach any previous console before attaching a new one
        // pid==0xFFFFFFFF is ATTACH_PARENT_PROCESS: ginject is started by the
        // cmd we want to read, so the parent path can work where an explicit
        // pid fails on LiberNT (AttachConsole -> ERROR_INVALID_HANDLE).
        if (!AttachConsole(pid == static_cast<DWORD>(-1)
                           ? ATTACH_PARENT_PROCESS : pid)) return false;
    }
    HANDLE h = GetStdHandle(STD_OUTPUT_HANDLE);
    bool ok = false;
    if (h != INVALID_HANDLE_VALUE) {
        CONSOLE_SCREEN_BUFFER_INFO info{};
        if (GetConsoleScreenBufferInfo(h, &info)) {
            SHORT first = rows > 0
                ? static_cast<SHORT>(info.dwSize.Y - (rows < info.dwSize.Y ? rows : info.dwSize.Y))
                : info.srWindow.Top;
            SHORT count = rows > 0
                ? static_cast<SHORT>(rows < info.dwSize.Y ? rows : info.dwSize.Y)
                : static_cast<SHORT>(info.srWindow.Bottom - info.srWindow.Top + 1);
            const SHORT width = info.dwSize.X;
            std::wstring line(static_cast<size_t>(width), L'\0');
            for (SHORT y = 0; y < count; ++y) {
                DWORD n = 0;
                COORD at{ 0, static_cast<SHORT>(first + y) };
                if (!ReadConsoleOutputCharacterW(h, line.data(),
                        static_cast<DWORD>(width), at, &n)) { ok = false; break; }
                std::wstring s(line.data(), n);
                while (!s.empty() && s.back() == L' ') s.pop_back();  // pad spaces
                out += utf16_to_utf8(s);
                if (y + 1 < count) out += "\n";
                ok = true;
            }
        }
    }
    FreeConsole();
    return ok;
}

// --------------------------------------------------------------- wire helpers
bool send_all(SOCKET s, const std::string& data) {
    size_t sent = 0;
    while (sent < data.size()) {
        int n = ::send(s, data.data() + sent, static_cast<int>(data.size() - sent), 0);
        if (n <= 0) return false;
        sent += static_cast<size_t>(n);
    }
    return true;
}

bool read_line(SOCKET s, std::string& line) {
    line.clear();
    char buf[512];
    while (line.size() < kMaxLine) {
        int n = ::recv(s, buf, sizeof(buf), 0);
        if (n == 0) return !line.empty();
        if (n < 0) return false;
        for (int i = 0; i < n; ++i) {
            if (buf[i] == '\n') return true;
            if (buf[i] != '\r') line.push_back(buf[i]);
        }
    }
    return false;
}

// ------------------------------------------------------------------ transport
bool parse_host_port(const std::string& spec, std::string& host, unsigned short& port) {
    size_t colon = spec.rfind(':');
    if (colon == std::string::npos || colon == 0 || colon + 1 == spec.size()) return false;
    host = spec.substr(0, colon);
    unsigned long p = 0;
    if (!parse_u32(spec.substr(colon + 1), p) || p == 0 || p > 65535) return false;
    port = static_cast<unsigned short>(p);
    return true;
}

sockaddr_in make_addr(const std::string& host, unsigned short port) {
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_port = htons(port);
    // Only numeric IPv4 on purpose: no DNS resolver inside the guest, and the
    // SLIRP gateway is always 10.0.2.2.
    unsigned int b0 = 0, b1 = 0, b2 = 0, b3 = 0;
    if (std::sscanf(host.c_str(), "%u.%u.%u.%u", &b0, &b1, &b2, &b3) == 4) {
        a.sin_addr.s_addr = htonl((b0 << 24) | (b1 << 16) | (b2 << 8) | b3);
    } else {
        a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    }
    return a;
}

// Loopback and the SLIRP gateway are the only peers allowed in listen mode.
// A guest on a bridged network can tighten this with a firewall; the point of
// the check is to avoid an accidental 0.0.0.0 control channel on a lab LAN.
bool peer_allowed(const sockaddr_in& peer) {
    unsigned long addr = ntohl(peer.sin_addr.s_addr);
    return (addr >> 24) == 127 || addr == 0x0A000202;  // 127/8 or 10.0.2.2
}

int run_client(SOCKET s) {
    char arch[32] = "x86";
#ifdef _WIN64
    std::strcpy(arch, "amd64");
#endif
    char greeting[160];
    std::snprintf(greeting, sizeof(greeting), "HELLO|%s|%s|%lu\n",
                  kVersion, arch, static_cast<unsigned long>(GetCurrentProcessId()));
    if (!send_all(s, greeting)) return 1;
    log_line("REPLY", greeting);

    std::string line;
    while (read_line(s, line)) {
        log_line("RECV", line);
        std::string reply;
        std::vector<std::string> tok = split_ws(line);
        const std::string cmd = tok.empty() ? "" : upper(tok[0]);

        if (cmd == "SLEEP") {
            unsigned long ms = 0;
            if (tok.size() == 2 && parse_u32(tok[1], ms) && ms <= 5000) {
                Sleep(static_cast<DWORD>(ms));
                reply = "OK|sleep";
            } else {
                reply = "ERR|usage: SLEEP <0..5000>";
            }
        } else if (cmd == "PING") {
            reply = "OK|pong";
        } else if (cmd == "ECHO") {
            size_t p = line.find(' ');
            reply = "OK|" + (p == std::string::npos ? "" : line.substr(p + 1));
        } else if (cmd == "DELAY") {
            unsigned long ms = 0;
            if (tok.size() == 2 && parse_u32(tok[1], ms) && ms <= 5000) {
                g_delay_ms = static_cast<DWORD>(ms);
                reply = "OK|delay=" + std::to_string(ms);
            } else {
                reply = "ERR|usage: DELAY <0..5000>";
            }
        } else if (cmd == "KEY") {
            bool ok = tok.size() == 2 && inject_key(tok[1]);
            reply = ok ? "OK|key" : "ERR|usage: KEY <name|vk>";
        } else if (cmd == "DOWN" || cmd == "UP") {
            bool up = (cmd == "UP");
            WORD vk = 0;
            DWORD mods = 0;
            bool ok = tok.size() == 2 && key_to_vk(tok[1], vk, mods) && send_key_event(vk, up);
            reply = ok ? (up ? "OK|up" : "OK|down") : "ERR|usage: DOWN|UP <name|vk>";
        } else if (cmd == "CHORD") {
            // CHORD ctrl+shift+a: modifiers are pressed in order, the base key
            // is tapped, then modifiers are released in reverse order.
            if (tok.size() != 2) {
                reply = "ERR|usage: CHORD ctrl+shift+a";
            } else {
                std::vector<std::string> parts;
                std::string cur;
                for (char c : tok[1]) {
                    if (c == '+') { parts.push_back(cur); cur.clear(); }
                    else cur.push_back(c);
                }
                parts.push_back(cur);
                bool ok = parts.size() >= 2;
                std::vector<WORD> held;
                for (size_t i = 0; ok && i + 1 < parts.size(); ++i) {
                    WORD vk = 0;
                    DWORD mods = 0;
                    ok = key_to_vk(parts[i], vk, mods) && send_key_event(vk, false);
                    if (ok) held.push_back(vk);
                }
                if (ok) ok = inject_key(parts.back());
                for (auto it = held.rbegin(); ok && it != held.rend(); ++it) {
                    ok = send_key_event(*it, true);
                }
                reply = ok ? "OK|chord" : "ERR|unknown chord key";
            }
        } else if (cmd == "TYPE") {
            size_t p = line.find(' ');
            bool ok = p != std::string::npos && inject_text(line.substr(p + 1));
            reply = ok ? "OK|type" : "ERR|usage: TYPE <utf-8 text>";
        } else if (cmd == "TYPEKS" || cmd == "KEYS") {
            size_t p = line.find(' ');
            bool ok = p != std::string::npos &&
                      inject_text_keystrokes(line.substr(p + 1));
            reply = ok ? "OK|typeks"
                       : "ERR|usage: TYPEKS <ascii text> (console needs scancodes)";
        } else if (cmd == "MOVE") {
            long x = 0, y = 0;
            bool ok = tok.size() == 3 && std::strtol(tok[1].c_str(), nullptr, 10) >= 0 &&
                      std::strtol(tok[2].c_str(), nullptr, 10) >= 0;
            if (ok) {
                x = std::strtol(tok[1].c_str(), nullptr, 10);
                y = std::strtol(tok[2].c_str(), nullptr, 10);
                ok = inject_mouse_move(x, y);
            }
            reply = ok ? "OK|move" : "ERR|usage: MOVE <x> <y>";
        } else if (cmd == "CLICK" || cmd == "DBLCLICK") {
            bool ok = (cmd == "CLICK" ? tok.size() <= 2 : tok.size() == 1) &&
                      inject_click(cmd == "CLICK" && tok.size() == 2 ? tok[1] : "left");
            if (ok && cmd == "DBLCLICK") {
                Sleep(static_cast<DWORD>(GetDoubleClickTime() / 4));
                ok = inject_click("left");
            }
            reply = ok ? "OK|click" : "ERR|usage: CLICK [left|right|middle]";
        } else if (cmd == "WHEEL") {
            long delta = 0;
            if (tok.size() == 2) delta = std::strtol(tok[1].c_str(), nullptr, 10);
            INPUT in{};
            in.type = INPUT_MOUSE;
            in.mi.dwFlags = MOUSEEVENTF_WHEEL;
            in.mi.mouseData = static_cast<DWORD>(delta);
            bool ok = tok.size() == 2 && SendInput(1, &in, sizeof(in)) == 1;
            reply = ok ? "OK|wheel" : "ERR|usage: WHEEL <delta>";
        } else if (cmd == "FG") {
            HWND hwnd = GetForegroundWindow();
            if (hwnd) g_last_hwnd = hwnd;
            std::wstring title, klass;
            if (hwnd) {
                int n = GetWindowTextLengthW(hwnd);
                title.assign(static_cast<size_t>(n < 0 ? 0 : n), L'\0');
                if (n > 0) GetWindowTextW(hwnd, &title[0], n + 1);
                wchar_t buf[256] = {};
                GetClassNameW(hwnd, buf, 256);
                klass = buf;
            }
            char buf[2048];
            std::snprintf(buf, sizeof(buf), "OK|hwnd=0x%p|class=%s|title=%s",
                          static_cast<void*>(hwnd),
                          escape_field(utf16_to_utf8(klass)).c_str(),
                          escape_field(utf16_to_utf8(title)).c_str());
            reply = buf;
        } else if (cmd == "EXEC") {
            // Start the program under test without a qmp.py typing step. A
            // console app gets its own console; GUI apps (Notepad etc.) simply
            // become foreground, which is what subsequent KEY commands need.
            size_t p = line.find(' ');
            std::string target = p == std::string::npos ? "" : line.substr(p + 1);
            bool ok = !target.empty() &&
                      WinExec(target.c_str(), SW_SHOWNORMAL) > 31;
            reply = ok ? "OK|exec" : "ERR|usage: EXEC <command line>";
        } else if (cmd == "SCREEN") {
            char buf[64];
            std::snprintf(buf, sizeof(buf), "OK|w=%d|h=%d",
                          GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN));
            reply = buf;
        } else if (cmd == "FGPID") {
            HWND fg = GetForegroundWindow();
            DWORD pid = 0;
            if (fg) GetWindowThreadProcessId(fg, &pid);
            char buf[96];
            std::snprintf(buf, sizeof(buf), "OK|hwnd=0x%p|pid=%lu",
                          static_cast<void*>(fg), static_cast<unsigned long>(pid));
            reply = buf;
        } else if (cmd == "CONSOLE") {
            // CONSOLE            -> foreground process, visible console rows
            // CONSOLE <pid>      -> that process, visible rows
            // CONSOLE <pid> <N>  -> that process, last N scrollback rows
            DWORD pid = 0;
            int rows = 0;
            if (tok.size() >= 2) {
                unsigned long v = 0;
                if (parse_u32(tok[1], v) && v > 0) pid = static_cast<DWORD>(v);
                else if (tok[1] == "parent") pid = static_cast<DWORD>(-1);
                else pid = GetCurrentProcessId();
                if (tok.size() >= 3) {
                    unsigned long r = 0;
                    if (parse_u32(tok[2], r) && r <= 5000) rows = static_cast<int>(r);
                }
            } else {
                HWND fg = GetForegroundWindow();
                if (fg) GetWindowThreadProcessId(fg, &pid);
            }
            std::string text;
            bool ok = read_console_buffer(pid, rows, text);
            reply = ok ? ("OK|" + std::to_string(text.size()) + "|console|" + escape_line(text))
                       : ("ERR|CONSOLE failed pid=" + std::to_string(pid) +
                          " err=" + std::to_string(GetLastError()));
        } else if (cmd == "CONIN" || cmd == "CONINT") {
            // CONIN  <text> -> text + Enter into the parent console's queue
            // CONINT <text> -> text only (no Enter)
            size_t p = line.find(' ');
            std::wstring w;
            bool ok = p != std::string::npos &&
                      utf8_to_wide(line.substr(p + 1), w) &&
                      write_console_input(w, cmd == "CONIN");
            reply = ok ? "OK|conin" : "ERR|usage: CONIN <utf-8 text> (console input)";
        } else if (cmd == "FOCUS") {
            unsigned long raw = 0;
            HWND h = nullptr;
            if (tok.size() == 2 && parse_u32(tok[1], raw)) {
                h = reinterpret_cast<HWND>(static_cast<uintptr_t>(raw));
            } else if (tok.size() == 1) {
                h = g_last_hwnd;  // FOCUS after FINDWIN -> no hard-coded handle
            }
            bool ok = h != nullptr && IsWindow(h);
            if (ok) {
                ShowWindow(h, SW_RESTORE);
                SetForegroundWindow(h);
                BringWindowToTop(h);
            }
            reply = ok ? "OK|focus" : "ERR|usage: FOCUS <hwnd>";
        } else if (cmd == "FINDWIN") {
            // Find a window by class name. Returns its HWND so READHWND can
            // address it directly, without relying on which window has focus.
            size_t p = line.find(' ');
            std::string cls = p == std::string::npos ? "" : line.substr(p + 1);
            HWND h = cls.empty() ? nullptr
                   : FindWindowA(cls.c_str(), nullptr);
            if (h) g_last_hwnd = h;
            char buf[64];
            std::snprintf(buf, sizeof(buf), "OK|hwnd=0x%p", static_cast<void*>(h));
            reply = buf;
        } else if (cmd == "CHILDREN") {
            // List immediate children: class name + HWND. Diagnostic for
            // "which control actually holds the text" on a new platform.
            unsigned long raw = 0;
            HWND parent = tok.size() == 2 && parse_u32(tok[1], raw)
                        ? reinterpret_cast<HWND>(static_cast<uintptr_t>(raw))
                        : g_last_hwnd;
            std::string out;
            if (parent && IsWindow(parent)) {
                for (HWND c = FindWindowExA(parent, nullptr, nullptr, nullptr);
                     c; c = FindWindowExA(parent, c, nullptr, nullptr)) {
                    char cls[128] = {};
                    GetClassNameA(c, cls, sizeof(cls));
                    char buf[192];
                    std::snprintf(buf, sizeof(buf), "%s=0x%p;", cls,
                                  static_cast<void*>(c));
                    out += buf;
                }
            }
            reply = "OK|" + escape_line(out);
        } else if (cmd == "FINDCHILD") {
            // Find a child window by class under a parent, e.g. Notepad's EDIT
            // control. Text lives in the child, not the top-level frame.
            unsigned long raw = 0;
            HWND parent = nullptr;
            std::string cls;
            if (tok.size() == 3) {
                parent = parse_u32(tok[1], raw)
                       ? reinterpret_cast<HWND>(static_cast<uintptr_t>(raw)) : nullptr;
                cls = tok[2];
            } else if (tok.size() == 2) {
                // FINDCHILD Edit -> use the window remembered by FINDWIN/EXEC.
                parent = g_last_hwnd;
                cls = tok[1];
            }
            HWND h = (parent && IsWindow(parent) && !cls.empty())
                   ? FindWindowExA(parent, nullptr, cls.c_str(), nullptr)
                   : nullptr;
            if (h) g_last_hwnd = h;
            char buf[64];
            std::snprintf(buf, sizeof(buf), "OK|hwnd=0x%p", static_cast<void*>(h));
            reply = buf;
        } else if (cmd == "READHWND") {
            // Read text straight from a window via cross-process WM_GETTEXT.
            // Bare READHWND uses the window FINDWIN/FINDCHILD last resolved.
            unsigned long raw = 0;
            HWND h = nullptr;
            if (tok.size() == 2 && parse_u32(tok[1], raw)) {
                h = reinterpret_cast<HWND>(static_cast<uintptr_t>(raw));
            } else if (tok.size() == 1) {
                h = g_last_hwnd;
            }
            std::string text;
            bool ok = h != nullptr && IsWindow(h);
            if (ok) {
                const size_t cap = 8192;
                std::wstring buf(cap, L'\0');
                LRESULT n = SendMessageTimeoutW(h, WM_GETTEXT,
                        static_cast<WPARAM>(cap), reinterpret_cast<LPARAM>(buf.data()),
                        SMTO_ABORTIFHUNG, 1000, nullptr);
                ok = n > 0;
                if (ok) { buf.resize(static_cast<size_t>(n)); text = utf16_to_utf8(buf); }
            }
            reply = ok ? ("OK|" + std::to_string(text.size()) + "|hwnd|" + escape_line(text))
                       : "ERR|READHWND failed";
        } else if (cmd == "CLEARHWND") {
            unsigned long raw = 0;
            HWND h = tok.size() == 2 && parse_u32(tok[1], raw)
                   ? reinterpret_cast<HWND>(static_cast<uintptr_t>(raw))
                   : nullptr;
            bool ok = h != nullptr && IsWindow(h);
            if (ok) {
                LRESULT r = SendMessageTimeoutW(h, WM_SETTEXT, 0,
                        reinterpret_cast<LPARAM>(L""), SMTO_ABORTIFHUNG, 1000, nullptr);
                ok = (r == TRUE);
            }
            reply = ok ? "OK|clearhwnd" : "ERR|CLEARHWND failed";
        } else if (cmd == "READ") {
            // Byte-exact readback via select-all + copy + clipboard. Reading
            // the focus HWND directly is unreliable (GetGUIThreadInfo(0) is
            // the *current* thread, not the foreground one), so the clipboard
            // round-trip is the trustworthy path for key-loss assertions.
            send_key_event(VK_CONTROL, false);
            send_key_event(static_cast<WORD>('A'), false);
            send_key_event(static_cast<WORD>('A'), true);
            send_key_event(VK_CONTROL, true);
            beat(); beat();
            send_key_event(VK_CONTROL, false);
            send_key_event(static_cast<WORD>('C'), false);
            send_key_event(static_cast<WORD>('C'), true);
            send_key_event(VK_CONTROL, true);
            Sleep(150);
            // EDIT first: on ReactOS the Ctrl+A/Ctrl+C round-trip does not
            // update the clipboard at all, so reading it returns the previous
            // run's text and looks like a pass (observed on 6080, 2026-12-15).
            // A direct WM_GETTEXT on the foreground edit control is truthful
            // on both platforms; the clipboard stays as the fallback for
            // controls that are not EDIT/RichEdit.
            std::string text;
            bool ok = false;
            std::string how = "edit";
            HWND fg = GetForegroundWindow();
            HWND edit = find_edit_descendant(fg, 0);
            if (edit) {
                const size_t cap = 8192;
                std::wstring buf(cap, L'\0');
                LRESULT n = SendMessageTimeoutW(edit, WM_GETTEXT,
                        static_cast<WPARAM>(cap),
                        reinterpret_cast<LPARAM>(buf.data()),
                        SMTO_ABORTIFHUNG, 1000, nullptr);
                if (n > 0) {
                    buf.resize(static_cast<size_t>(n));
                    text = utf16_to_utf8(buf);
                    ok = true;
                }
            }
            if (!ok) {
                ok = read_clipboard_text(text);
                how = "clip";
            }
            reply = ok ? ("OK|" + std::to_string(text.size()) + "|" + how +
                          "|" + escape_line(text))
                       : "ERR|read failed (no edit control + clipboard)";
        } else if (cmd == "CLEAR") {
            // Select-all then Delete in the focused edit control: gives each
            // key sequence a clean buffer to be measured against.
            bool ok = send_key_event(VK_CONTROL, false);
            ok = ok && send_key_event(static_cast<WORD>('A'), false);
            ok = ok && send_key_event(static_cast<WORD>('A'), true);
            ok = ok && send_key_event(VK_CONTROL, true);
            beat();
            ok = ok && send_key_event(VK_DELETE, false);
            ok = ok && send_key_event(VK_DELETE, true);
            reply = ok ? "OK|clear" : "ERR|clear failed";
        } else if (cmd == "RESTORE") {
            bool ok = g_startup_hwnd != nullptr && IsWindow(g_startup_hwnd);
            if (ok) {
                ShowWindow(g_startup_hwnd, SW_RESTORE);
                SetForegroundWindow(g_startup_hwnd);
            }
            reply = ok ? "OK|restore" : "ERR|no startup window";
        } else if (cmd == "QUIT") {
            reply = "OK|bye";
            std::string out = reply + "\n";
            send_all(s, out);
            log_line("REPLY", reply);
            return 0;
        } else {
            reply = "ERR|unknown command: " + cmd;
        }

        std::string out = reply + "\n";
        if (!send_all(s, out)) return 1;
        log_line("REPLY", reply);
    }
    return 0;
}

void usage() {
    std::printf(
        "ginject - guest-side keyboard/mouse injection service (test tool)\n"
        "Usage: ginject.exe [options]\n"
        "  --connect HOST:PORT   dial a host listener (default mode target)\n"
        "  --port N              listen on 0.0.0.0:N (needs QEMU hostfwd)\n"
        "  --delay MS            pause between key events (default %lu, 0..5000)\n"
        "  --log PATH            append a protocol trace to PATH\n"
        "  --help                show this text\n",
        static_cast<unsigned long>(kDefaultDelayMs));
}

}  // namespace

int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int) {
    // GUI subsystem on purpose: a console version would open a second cmd
    // window when launched with `start`, stealing focus from the app under
    // test. Diagnostics go to --log instead of stdout.
    const std::vector<std::string> args = command_line_args();
    g_startup_hwnd = GetForegroundWindow();
    std::string connect_spec;
    unsigned short port = kDefaultPort;
    bool have_connect = false;
    for (size_t i = 0; i < args.size(); ++i) {
        const std::string& a = args[i];
        if (a == "--help" || a == "-h") { usage(); return 0; }
        if (a == "--connect" && i + 1 < args.size()) {
            connect_spec = args[++i]; have_connect = true; continue;
        }
        if (a == "--port" && i + 1 < args.size()) {
            unsigned long p = 0;
            if (!parse_u32(args[++i], p) || p == 0 || p > 65535) return 2;
            port = static_cast<unsigned short>(p);
            continue;
        }
        if (a == "--delay" && i + 1 < args.size()) {
            unsigned long ms = 0;
            if (!parse_u32(args[++i], ms) || ms > 5000) return 2;
            g_delay_ms = static_cast<DWORD>(ms);
            continue;
        }
        if (a == "--log" && i + 1 < args.size()) { g_log_path = args[++i]; continue; }
        return 2;
    }

    WSADATA wsa{};
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
        std::fprintf(stderr, "ginject: WSAStartup failed\n");
        return 1;
    }

    SOCKET listener = INVALID_SOCKET;
    SOCKET client = INVALID_SOCKET;
    if (have_connect) {
        std::string host;
        unsigned short remote = 0;
        if (!parse_host_port(connect_spec, host, remote)) {
            std::fprintf(stderr, "ginject: --connect expects HOST:PORT\n");
            return 2;
        }
        sockaddr_in addr = make_addr(host, remote);
        for (int attempt = 1; attempt <= 20; ++attempt) {
            client = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
            if (client != INVALID_SOCKET &&
                ::connect(client, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == 0) {
                break;
            }
            if (client != INVALID_SOCKET) ::closesocket(client);
            client = INVALID_SOCKET;
            Sleep(500);  // host listener may still be starting
        }
        if (client == INVALID_SOCKET) {
            std::fprintf(stderr, "ginject: cannot connect to %s\n", connect_spec.c_str());
            WSACleanup();
            return 1;
        }
    } else {
        listener = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        if (listener == INVALID_SOCKET) {
            std::fprintf(stderr, "ginject: socket failed\n");
            WSACleanup();
            return 1;
        }
        sockaddr_in addr = make_addr("0.0.0.0", port);
        if (::bind(listener, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0 ||
            ::listen(listener, 1) != 0) {
            std::fprintf(stderr, "ginject: bind/listen failed on port %u\n", port);
            ::closesocket(listener);
            WSACleanup();
            return 1;
        }
        sockaddr_in peer{};
        int peer_len = sizeof(peer);
        client = ::accept(listener, reinterpret_cast<sockaddr*>(&peer), &peer_len);
        ::closesocket(listener);
        if (client == INVALID_SOCKET || !peer_allowed(peer)) {
            std::fprintf(stderr, "ginject: peer rejected (only 127/8 and 10.0.2.2)\n");
            if (client != INVALID_SOCKET) ::closesocket(client);
            WSACleanup();
            return 1;
        }
    }

    int rc = run_client(client);
    ::shutdown(client, SD_BOTH);
    ::closesocket(client);
    WSACleanup();
    return rc;
}
