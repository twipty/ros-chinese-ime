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
// opens the small menu (toggle / settings). The icon is shown only while the
// owning thread is foreground, the same lifetime as the floating toolbar.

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
constexpr UINT kMenuToggle = 1;
constexpr UINT kMenuSettings = 2;

HWND g_tray_wnd = nullptr;
HICON g_tray_icon = nullptr;
UINT g_taskbar_created = 0;
bool g_tray_added = false;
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
    SetForegroundWindow(g_tray_wnd);
    const UINT cmd = static_cast<UINT>(TrackPopupMenu(
        menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, pt.x, pt.y, 0, g_tray_wnd,
        nullptr));
    DestroyMenu(menu);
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
    if (g_taskbar_created != 0 && msg == g_taskbar_created) {
        // Explorer restarted: our icon vanished with its tray.
        g_tray_added = false;
        if (g_tray_owner != nullptr) tray_add();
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

}  // namespace rospinyin::tip
