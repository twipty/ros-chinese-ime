// RosPinyin TIP - notification-area icon (input method icon) under LiberNT
// SPDX-License-Identifier: MIT
//
// Why the TIP owns a tray icon: on LiberNT 4b393a4 the platform language bar
// never shows. The default image does not start ctfmon at logon, and even
// after `start ctfmon` msutb's CTipbarWnd::ShowFloating (base/ctf/msutb/
// msutb.cpp) as well as msctf's ITfLangBarMgr::ShowFloating /
// GetShowFloatingStatus (base/ctf/msctf/langbarmgr.cpp) are E_NOTIMPL, so a
// TIP that waits for the language bar has no icon at all. Shell_NotifyIconW
// does work through the explorer tray (verified on the Dec clone), so the
// TIP owns one tray icon: left-click toggles Chinese/English and right-click
// opens the small menu (toggle / settings). DEF-020 A: every TIP process
// reconciles its own icon against the single foreground window, so three
// hosts (explorer + two cmd windows) can never leave three roses behind.
// A low-frequency WM_TIMER on the hidden tray window is the watchdog for
// hosts whose OnSetFocus(FALSE) never arrives (desktop/taskbar focus).

#include "tip_internal.hpp"

#include "resource.h"  // IDI_ROSPINYIN (the product icon, shared with the .ime)

#include <imfw/scheme.hpp>

#include <windows.h>
#include <shellapi.h>

#include "tsf_session.hpp"

namespace rospinyin::tip {
namespace {

const wchar_t kTrayClass[] = L"RosPinyinTipTrayWnd";
constexpr UINT kTrayCallback = WM_APP + 0x51;
constexpr UINT kTrayIconId = 1;
constexpr UINT kTrayWatchdogId = 1;
// A focus hand-over is a user gesture (hundreds of ms); 350 ms hides a stale
// icon well inside one interaction without polling the shell at key speed.
constexpr UINT kTrayWatchdogMs = 350;
constexpr UINT kMenuToggle = 1;
constexpr UINT kMenuSettings = 2;

HWND g_tray_wnd = nullptr;
HICON g_tray_icon = nullptr;
UINT g_taskbar_created = 0;
bool g_tray_added = false;
bool g_watchdog_running = false;
bool g_context_menu_open = false;
TextService* g_tray_owner = nullptr;

imfw::tsf::Session* owner_session() {
    if (g_tray_owner == nullptr) return nullptr;
    ITfContext* context = g_tray_owner->active_context();
    if (context == nullptr) return nullptr;
    return imfw::tsf::acquire_session(context, g_tray_owner->client_id());
}

void tray_toggle_open() {
    if (g_tray_owner == nullptr) return;
    imfw::tsf::Session* session = owner_session();
    if (session == nullptr) {
        // Tray clicked before the first key arrived on this thread.
        g_tray_owner->adopt_focus_context();
        session = owner_session();
    }
    if (session == nullptr) return;
    session->host.set_open(!session->host.is_open());
    toolbar_sync(g_tray_owner);
}

void tray_settings() {
    if (g_tray_owner == nullptr) return;
    if (imfw::scheme_instance().configure(g_tray_wnd)) {
        imfw::tsf::reload_sessions();
        toolbar_sync(g_tray_owner);
    }
}

void tray_context_menu() {
    HMENU menu = CreatePopupMenu();
    if (menu == nullptr) return;
    AppendMenuW(menu, MF_STRING, kMenuToggle, L"中/英文切换");
    AppendMenuW(menu, MF_STRING, kMenuSettings, L"设置…");
    POINT pt{};
    GetCursorPos(&pt);
    // Keep the icon alive while the menu is modal: the watchdog keeps
    // ticking inside TrackPopupMenu, and a shell may move foreground to the
    // overflow panel while the menu is open (DEF-020 M3).
    g_context_menu_open = true;
    SetForegroundWindow(g_tray_wnd);
    const UINT cmd = static_cast<UINT>(TrackPopupMenu(
        menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, pt.x, pt.y, 0, g_tray_wnd,
        nullptr));
    g_context_menu_open = false;
    DestroyMenu(menu);
    // Official tray-menu pattern: a trailing WM_NULL releases the shell's
    // foreground lock after the popup closes. S6 confirms it on both hosts.
    PostMessageW(g_tray_wnd, WM_NULL, 0, 0);
    if (cmd == kMenuToggle) {
        tray_toggle_open();
    } else if (cmd == kMenuSettings) {
        tray_settings();
    }
}

bool tray_add() {
    if (g_tray_wnd == nullptr) return false;
    if (g_tray_icon == nullptr) {
        g_tray_icon = static_cast<HICON>(LoadImageW(
            g_dll_module, MAKEINTRESOURCEW(IDI_ROSPINYIN), IMAGE_ICON, 16, 16,
            LR_DEFAULTCOLOR));
        if (g_tray_icon == nullptr)
            g_tray_icon = LoadIconW(nullptr, MAKEINTRESOURCEW(32512));  // IDI_APPLICATION
    }
    NOTIFYICONDATAW nid{};
    nid.cbSize = sizeof(nid);
    nid.hWnd = g_tray_wnd;
    nid.uID = kTrayIconId;
    nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    nid.uCallbackMessage = kTrayCallback;
    nid.hIcon = g_tray_icon;
    lstrcpynW(nid.szTip, L"RosPinyin 拼音输入法", 64);
    g_tray_added = Shell_NotifyIconW(NIM_ADD, &nid) != FALSE;
    return g_tray_added;
}

void tray_remove() {
    if (g_tray_wnd == nullptr || !g_tray_added) return;
    NOTIFYICONDATAW nid{};
    nid.cbSize = sizeof(nid);
    nid.hWnd = g_tray_wnd;
    nid.uID = kTrayIconId;
    Shell_NotifyIconW(NIM_DELETE, &nid);
    g_tray_added = false;
}

LRESULT CALLBACK tray_proc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_TIMER && wParam == kTrayWatchdogId) {
        // Only the tray window's own watchdog; the shared UI layer has its
        // own WM_TIMER ids on the popup windows and never reaches here.
        toolbar_watchdog_tick();
        return 0;
    }
    if (g_taskbar_created != 0 && msg == g_taskbar_created) {
        // Explorer restarted: the tray was rebuilt empty. Let reconciliation
        // re-add only if this process is still the foreground TIP; a blind
        // tray_add() here is exactly how a stale host resurrects a duplicate.
        g_tray_added = false;
        toolbar_watchdog_tick();
        return 0;
    }
    if (msg == kTrayCallback) {
        switch (static_cast<UINT>(lParam)) {
        case WM_LBUTTONUP:
        case WM_LBUTTONDBLCLK:
            tray_toggle_open();
            return 0;
        case WM_RBUTTONUP:
            tray_context_menu();
            return 0;
        default:
            return 0;
        }
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

bool tray_ensure_window() {
    if (g_tray_wnd != nullptr) return true;
    const HINSTANCE inst =
        g_dll_module != nullptr ? g_dll_module : GetModuleHandleW(nullptr);
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = &tray_proc;
    wc.hInstance = inst;
    wc.lpszClassName = kTrayClass;
    RegisterClassExW(&wc);  // already-registered is fine on re-activation
    g_tray_wnd = CreateWindowExW(0, kTrayClass, L"", WS_OVERLAPPED, 0, 0, 0, 0,
                                 nullptr, nullptr, inst, nullptr);
    if (g_taskbar_created == 0)
        g_taskbar_created = RegisterWindowMessageW(L"TaskbarCreated");
    return g_tray_wnd != nullptr;
}

// Shell surfaces are never text targets. Windows 11 puts the desktop on
// explorer's own TIP thread and that thread still reports a TSF focus
// document, so Win+D left the toolbar and tray icon on the empty desktop
// (DEF-024). The desktop/taskbar class names are shared with ReactOS's
// explorer.
bool is_shell_surface(HWND hwnd) {
    wchar_t cls[32] = {};
    if (GetClassNameW(hwnd, cls, 32) == 0) return false;
    return lstrcmpiW(cls, L"Progman") == 0 ||
           lstrcmpiW(cls, L"WorkerW") == 0 ||
           lstrcmpiW(cls, L"Shell_TrayWnd") == 0 ||
           lstrcmpiW(cls, L"Shell_SecondaryTrayWnd") == 0;
}

}  // namespace

void tray_show(TextService* service) {
    if (service == nullptr) return;
    if (!tray_ensure_window()) return;
    // The icon belongs to the window, not to one TextService: a second
    // TextService in this process simply becomes the click target. Re-adding
    // it on every hand-over would leave duplicate icons on shells whose
    // NIM_DELETE is unreliable (observed on LiberNT's explorer tray).
    g_tray_owner = service;
    if (!g_tray_added) tray_add();
}

void tray_hide(TextService* service) {
    if (service == nullptr || g_tray_owner != service) return;
    tray_remove();
    g_tray_owner = nullptr;
}

void tray_watchdog_start() {
    if (!tray_ensure_window() || g_watchdog_running) return;
    // The timer survives icon show/hide: a non-foreground host MUST keep
    // polling, otherwise it can never notice that it became foreground again.
    g_watchdog_running = SetTimer(g_tray_wnd, kTrayWatchdogId,
                                  kTrayWatchdogMs, nullptr) != 0;
}

void tray_watchdog_stop() {
    if (!g_watchdog_running) return;
    if (g_tray_wnd != nullptr) KillTimer(g_tray_wnd, kTrayWatchdogId);
    g_watchdog_running = false;
}

bool tip_has_foreground_focus(TextService* service) {
    if (service == nullptr || service->client_id() == 0) return false;
    // A modal tray menu keeps its own icon; the shell's overflow panel may
    // briefly own the foreground while the menu is up.
    if (g_context_menu_open && g_tray_owner == service) return true;
    // TSF focus document is the primary signal when the host exposes one;
    // Win32 foreground information cross-checks it (two threads can briefly
    // report a document during a hand-over). Console hosts such as cmd.exe
    // keep the TIP active without publishing a TSF top document -- measured
    // on the clone -- so they are accepted once the foreground thread is
    // ours. Never accept a non-foreground thread: that is the DEF-020
    // duplicate.
    //
    // Real Windows TSF hosts are not always one-thread-per-window: Windows 11
    // Notepad puts the top-level window on one thread and the TSF text
    // service on another thread of the same process (measured 2026-12-15:
    // foreground window thread 1192, TSF threads 5136/9112, only 5136 has
    // the focus document). A thread-equality-only test then rejected every
    // TIP thread and the toolbar never appeared (DEF-024). Accept this TIP
    // thread once the foreground window belongs to our own process AND the
    // thread has an input-focus signal (OnSetFocus / key context / focus
    // document): GetFocus() alone can stay null after Win+D or Alt+Tab even
    // though the same thread keeps receiving and committing keys, which is
    // how "Notepad active and typing, no toolbar" happens. The process gate
    // still rejects every background host, and the side-by-side idle TIP
    // thread of the same process has no focus signal, so the one-icon rule
    // is unchanged.
    const bool tsf_focus = service->has_focus_document();
    HWND foreground = GetForegroundWindow();
    if (foreground == nullptr) return tsf_focus;
    if (is_shell_surface(foreground)) return false;
    DWORD foreground_pid = 0;
    const DWORD thread = GetWindowThreadProcessId(foreground, &foreground_pid);
    if (thread == 0) return tsf_focus;
    if (thread == GetCurrentThreadId()) return true;
    if (foreground_pid != GetCurrentProcessId()) return false;
    return service->has_input_focus();
}

}  // namespace rospinyin::tip
