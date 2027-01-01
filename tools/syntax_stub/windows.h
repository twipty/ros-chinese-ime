// RosPinyin - Simplified Chinese pinyin IME for ReactOS
// SPDX-License-Identifier: MIT
// See LICENSE and NOTICE.txt at the repository root.
//
// Thin Windows type stub for HOST-ONLY syntax checking:
//   g++ -std=c++17 -fsyntax-only -Itools/syntax_stub ...
// It declares just enough of the Win32 surface to compile-check ime/*.cpp
// and tools/install-rospinyin/install.cpp on Linux CI. Nothing here is linked,
// shipped, or used by the real Windows/ReactOS build. Constant values are
// illustrative; the product build takes them from the real <windows.h>.

#pragma once

#include <cstddef>
#include <cstdint>

using BOOL     = int;
using DWORD    = std::uint32_t;
using UINT     = unsigned int;
using INT      = int;
using WORD     = std::uint16_t;
using BYTE     = unsigned char;
using LONG     = std::int32_t;
using LSTATUS  = LONG;
using REGSAM   = DWORD;
using WCHAR    = wchar_t;
using TCHAR    = wchar_t;

using LPWSTR   = wchar_t*;
using LPCWSTR  = const wchar_t*;
using LPTSTR   = wchar_t*;
using LPCTSTR  = const wchar_t*;
using LPBYTE   = BYTE*;
using LPVOID   = void*;
using LPCVOID  = const void*;

using WPARAM   = std::uintptr_t;
using LPARAM   = std::intptr_t;
using LRESULT  = std::intptr_t;
using LONG_PTR = std::intptr_t;
using DWORD_PTR = std::uintptr_t;
using UINT_PTR  = std::uintptr_t;
using ATOM     = std::uint16_t;
using COLORREF = DWORD;

using VOID      = void;
using PVOID     = void*;
using LONGLONG  = std::int64_t;
struct LARGE_INTEGER { LONGLONG QuadPart; };
using INT_PTR   = std::intptr_t;
using HANDLE    = void*;
using HINSTANCE = void*;
using HWND      = void*;
using HKL       = void*;
using HKEY      = void*;
using HDC       = void*;
using HBITMAP   = void*;
using HICON     = void*;
using HCURSOR   = void*;
using HBRUSH    = void*;
using HPEN      = void*;
using HGDIOBJ   = void*;
using HFONT     = void*;
using HMENU     = void*;
using HMODULE   = void*;
using LANGID    = WORD;
using HRESULT   = LONG;
struct STARTUPINFOW {
    DWORD cb;
};
struct PROCESS_INFORMATION {
    HANDLE hProcess;
    HANDLE hThread;
};

using LPSTR  = char*;
using LPCSTR = const char*;

#define WINAPI
#define CALLBACK
#define TRUE  1
#define FALSE 0

// msctfime_inquire_unicode(): dynamic probe of System32\msctfime.ime.
using FARPROC = INT_PTR (WINAPI*)();
HMODULE WINAPI LoadLibraryW(LPCWSTR);
FARPROC WINAPI GetProcAddress(HMODULE, LPCSTR);
BOOL    WINAPI FreeLibrary(HMODULE);

// P2: keyboard-layout plumbing used by tools/install-rospinyin/ime_prep.hpp.
// Syntax-only: the stub never links, so these need no definitions.
#define KLF_ACTIVATE 0x00000001
#define KLF_REORDER  0x00000002
int  WINAPI GetKeyboardLayoutList(int nBuff, HKL* lpList);
BOOL WINAPI UnloadKeyboardLayout(HKL hkl);
HKL  WINAPI LoadKeyboardLayoutW(LPCWSTR pwszKLID, UINT uFlags);
#define S_OK 0
#define SUCCEEDED(hr) (((HRESULT)(hr)) >= 0)
#define MAKELONG(a, b) ((LONG)(((DWORD)((WORD)(a))) | ((DWORD)((WORD)(b)) << 16)))

#define MAX_PATH 260
#define CS_IME   0x00001000
#define WM_CREATE  0x0001
#define WM_DESTROY 0x0002
#define DLL_PROCESS_ATTACH 1
#define DLL_PROCESS_DETACH 0
#define DLL_THREAD_ATTACH  2
#define DLL_THREAD_DETACH  3

#define REG_SZ         1
#define REG_DWORD      4
#define REG_MULTI_SZ   7
#define REG_EXPAND_SZ  2
#define REG_OPTION_NON_VOLATILE 0
#define KEY_READ       0x20019
#define KEY_WRITE      0x20006
#define KEY_QUERY_VALUE 0x0001
#define KEY_SET_VALUE  0x0002
#define HKEY_CLASSES_ROOT ((HKEY)(std::uintptr_t)0x80000000u)
#define ERROR_SUCCESS  0
#define INVALID_FILE_ATTRIBUTES 0xFFFFFFFFu

// Rename-in-place and its error codes (install.cpp:move_aside).
// A mapped .ime cannot be overwritten, only renamed around.
#define MOVEFILE_REPLACE_EXISTING 0x00000001u
#define MOVEFILE_DELAY_UNTIL_REBOOT 0x00000004u
#define ERROR_ACCESS_DENIED       5u
#define ERROR_SHARING_VIOLATION   32u
#define GetFileExInfoStandard     0

// File I/O (imedat_loader.cpp).
#define GENERIC_READ          0x80000000u
#define GENERIC_WRITE         0x40000000u
#define FILE_SHARE_READ       0x00000001u
#define FILE_SHARE_DELETE     0x00000004u
#define INFINITE              0xFFFFFFFFu
#define OPEN_EXISTING         3u
#define FILE_ATTRIBUTE_NORMAL 0x00000080u
#define INVALID_HANDLE_VALUE  reinterpret_cast<HANDLE>(static_cast<std::uintptr_t>(-1))
#define INVALID_FILE_SIZE     0xFFFFFFFFu

// Virtual keys used by imm_entry.cpp.
#define VK_BACK        0x08
#define VK_TAB         0x09
#define VK_RETURN      0x0D
#define VK_SHIFT       0x10
#define VK_CONTROL     0x11
#define VK_MENU        0x12
#define VK_CAPITAL     0x14
#define VK_ESCAPE      0x1B
#define VK_SPACE       0x20
#define VK_PRIOR       0x21
#define VK_NEXT        0x22
#define VK_END         0x23
#define VK_HOME        0x24
#define VK_LEFT        0x25
#define VK_UP          0x26
#define VK_RIGHT       0x27
#define VK_DOWN        0x28
#define VK_INSERT      0x2D
#define VK_DELETE      0x2E
#define VK_LSHIFT      0xA0
#define VK_RSHIFT      0xA1
#define VK_LCONTROL    0xA2
#define VK_RCONTROL    0xA3
#define VK_LMENU       0xA4
#define VK_RMENU       0xA5
#define VK_ADD         0x6B
#define VK_SUBTRACT    0x6D
#define VK_OEM_3       0xC0
#define VK_OEM_4       0xDB
#define VK_OEM_5       0xDC
#define VK_OEM_6       0xDD
#define VK_OEM_7       0xDE
#define VK_OEM_1       0xBA
#define VK_OEM_2       0xBF
#define VK_OEM_PLUS    0xBB
#define VK_OEM_COMMA   0xBC
#define VK_OEM_MINUS   0xBD
#define VK_OEM_PERIOD  0xBE
#define KEYEVENTF_KEYUP 0x0002

// Stock brushes handed to GetStockObject() (ui/*.cpp).
#define WHITE_BRUSH   0
#define LTGRAY_BRUSH  1
#define GRAY_BRUSH    2
#define DKGRAY_BRUSH  3
#define BLACK_BRUSH   4
#define NULL_BRUSH    5
#define PS_SOLID      0

#define SM_CXSCREEN 0
#define SM_CYSCREEN 1
#define SPI_GETWORKAREA 0x0030
#define HWND_TOPMOST reinterpret_cast<HWND>(static_cast<std::intptr_t>(-1))
#define RGB(r, g, b) (static_cast<COLORREF>((r) | ((g) << 8) | ((b) << 16)))
#define SRCCOPY 0x00CC0020u

// Window styles, messages and GDI metrics used by framework/platform/win32/ui.
// These used to be guessed in each production TU with #ifndef blocks (A-P2-11).
// They belong to the Win32 SDK (winuser.h / wingdi.h); the host stub supplies
// illustrative values here, while real builds take them from <windows.h>.
#define GWLP_USERDATA      (-21)
#define GW_CHILD           5
#define GW_HWNDNEXT        2
#define WS_POPUP           0x80000000L
#define WS_EX_TOOLWINDOW   0x00000080L
#define WS_EX_TOPMOST      0x00000008L
#define WS_EX_NOACTIVATE   0x08000000L
#define SW_HIDE            0
#define SW_SHOWNOACTIVATE  4
#define SWP_NOSIZE         0x0001
#define SWP_NOMOVE         0x0002
#define SWP_NOZORDER       0x0004
#define SWP_NOACTIVATE     0x0010
#define SWP_SHOWWINDOW     0x0040
#define WM_PAINT           0x000F
#define WM_CLOSE           0x0010
#define WM_ERASEBKGND      0x0014
#define WM_MOUSEACTIVATE   0x0021
#define WM_LBUTTONDOWN     0x0201
#define WM_LBUTTONUP       0x0202
#define WM_RBUTTONDOWN     0x0204
#define WM_RBUTTONUP       0x0205
#define WM_MOUSEMOVE       0x0200
#define WM_NCHITTEST       0x0084
#define WM_NCLBUTTONDOWN   0x00A1
#define WM_TIMER           0x0113
#define WM_MOVE            0x0005
#define WM_ENTERSIZEMOVE   0x0231
#define WM_EXITSIZEMOVE    0x0232
#define HTCLIENT           1
#define HTCAPTION          2
#define HTTRANSPARENT      (-1)
#define WM_KEYDOWN         0x0100
#define WM_CHAR            0x0102
#define WM_COMMAND         0x0111
#define WM_SETTEXT         0x000C
#define WM_SETFONT         0x0030
#define WM_GETTEXT         0x000D
#define WM_GETTEXTLENGTH   0x000E
#define WM_SETCURSOR       0x0020
#define WM_INITDIALOG      0x0110
#define MA_NOACTIVATE      0x0004

// M6/P9: standard controls + messages for the settings dialog and toolbar.
#define BS_PUSHBUTTON      0x00000000L
#define BS_CHECKBOX        0x00000002L
#define BS_AUTOCHECKBOX    0x00000003L
#define BS_DEFPUSHBUTTON   0x00000001L
#define BS_GROUPBOX        0x00000007L
#define SS_LEFT            0x00000000L
#define ES_LEFT            0x00000000L
#define ES_AUTOHSCROLL     0x00000080L
#define CBS_DROPDOWNLIST   0x00000003L
#define CBS_HASSTRINGS     0x00000200L
#define WS_CHILD           0x40000000L
#define WS_VISIBLE         0x10000000L
#define WS_BORDER          0x00800000L
#define WS_TABSTOP         0x00010000L
#define WS_CAPTION         0x00C00000L
#define WS_SYSMENU         0x00080000L
#define WS_CLIPSIBLINGS    0x04000000L
#define WS_CLIPCHILDREN    0x02000000L
#define WS_OVERLAPPEDWINDOW 0x00CF0000L
#define WS_EX_DLGMODALFRAME 0x00000001L
#define WS_EX_CONTROLPARENT 0x00010000L
#define CW_USEDEFAULT      ((int)0x80000000)
#define SW_SHOW            5
#define BN_CLICKED         0
#define CBN_SELCHANGE      1
#define CB_ADDSTRING       0x0143
#define CB_SETCURSEL       0x014E
#define CB_GETCURSEL       0x0147
#define CB_GETLBTEXT       0x0148
#define BM_SETCHECK        0x00F1
#define BM_GETCHECK        0x00F0
#define BST_UNCHECKED      0x0000
#define BST_CHECKED        0x0001
#define IDC_STATIC         (-1)
#define MAKEWPARAM(l, h)   ((WPARAM)(((unsigned short)(l)) | ((WPARAM)(unsigned short)(h) << 16)))
#define LOWORD(l)          ((WORD)((DWORD_PTR)(l) & 0xFFFF))
#define HIWORD(l)          ((WORD)(((DWORD_PTR)(l) >> 16) & 0xFFFF))
#define GET_X_LPARAM(l)    ((int)(short)LOWORD(l))
#define GET_Y_LPARAM(l)    ((int)(short)HIWORD(l))
#define TRANSPARENT        1
#define FW_NORMAL          400
#define DEFAULT_CHARSET    1
#define OUT_DEFAULT_PRECIS 0
#define CLIP_DEFAULT_PRECIS 0
#define DEFAULT_QUALITY    1
#define DEFAULT_PITCH      8
#define FF_DONTCARE        0
#define LF_FACESIZE        32

#define HKEY_CURRENT_USER  reinterpret_cast<HKEY>(static_cast<std::uintptr_t>(0x80000001u))
#define HKEY_LOCAL_MACHINE reinterpret_cast<HKEY>(static_cast<std::uintptr_t>(0x80000002u))

struct POINT { LONG x; LONG y; };
struct SIZE  { LONG cx; LONG cy; };
struct RECT  { LONG left; LONG top; LONG right; LONG bottom; };

struct FILETIME { DWORD dwLowDateTime; DWORD dwHighDateTime; };

// GetFileAttributesExW payload (tools/install-rospinyin/install.cpp:file_size).
struct WIN32_FILE_ATTRIBUTE_DATA {
    DWORD    dwFileAttributes;
    FILETIME ftCreationTime;
    FILETIME ftLastAccessTime;
    FILETIME ftLastWriteTime;
    DWORD    nFileSizeHigh;
    DWORD    nFileSizeLow;
};

struct PAINTSTRUCT {
    HDC   hdc;
    BOOL  fErase;
    RECT  rcPaint;
    BOOL  fRestore;
    BOOL  fIncUpdate;
    BYTE  rgbReserved[32];
};

struct MSG {
    HWND    hwnd;
    UINT    message;
    WPARAM  wParam;
    LPARAM  lParam;
    DWORD   time;
    POINT   pt;
};

struct CREATESTRUCTW {
    LPVOID    lpCreateParams;
    HINSTANCE hInstance;
    HMENU     hMenu;
    HWND      hwndParent;
    int       cy, cx, y, x;
    LONG      style;
    LPCWSTR   lpszName;
    LPCWSTR   lpszClass;
    DWORD     dwExStyle;
};

struct CRITICAL_SECTION {
    void*         DebugInfo;
    LONG          LockCount;
    LONG          RecursionCount;
    HANDLE        OwningThread;
    HANDLE        LockSemaphore;
    std::uintptr_t SpinCount;
};

struct WNDCLASSEXW {
    UINT      cbSize;
    UINT      style;
    LRESULT (CALLBACK* lpfnWndProc)(HWND, UINT, WPARAM, LPARAM);
    INT       cbClsExtra;
    INT       cbWndExtra;
    HINSTANCE hInstance;
    HICON     hIcon;
    HCURSOR   hCursor;
    HBRUSH    hbrBackground;
    LPCWSTR   lpszMenuName;
    LPCWSTR   lpszClassName;
    HICON     hIconSm;
};

extern "C" {

BOOL   WINAPI DisableThreadLibraryCalls(HINSTANCE);
ATOM   WINAPI RegisterClassExW(const WNDCLASSEXW*);
BOOL   WINAPI UnregisterClassW(LPCWSTR, HINSTANCE);
LRESULT WINAPI DefWindowProcW(HWND, UINT, WPARAM, LPARAM);

UINT   WINAPI GetSystemDirectoryW(LPWSTR, UINT);
UINT   WINAPI GetWindowsDirectoryW(LPWSTR, UINT);
DWORD  WINAPI GetModuleFileNameW(HINSTANCE, LPWSTR, DWORD);
BOOL   WINAPI CopyFileW(LPCWSTR, LPCWSTR, BOOL);
BOOL   WINAPI DeleteFileW(LPCWSTR);
BOOL   WINAPI MoveFileExW(LPCWSTR, LPCWSTR, DWORD);
DWORD  WINAPI GetFileAttributesW(LPCWSTR);
BOOL   WINAPI GetFileAttributesExW(LPCWSTR, int, LPVOID);
DWORD  WINAPI GetLastError(void);
BOOL   WINAPI Wow64DisableWow64FsRedirection(PVOID*);
BOOL   WINAPI CreateProcessW(LPCWSTR, LPWSTR, LPVOID, LPVOID, BOOL, DWORD, LPVOID, LPCWSTR, STARTUPINFOW*, PROCESS_INFORMATION*);
DWORD  WINAPI WaitForSingleObject(HANDLE, DWORD);
BOOL   WINAPI GetExitCodeProcess(HANDLE, DWORD*);
int    _wcsicmp(const wchar_t*, const wchar_t*);
BOOL   WINAPI Wow64RevertWow64FsRedirection(PVOID);

// File I/O (ime/dat_loader.cpp).
HANDLE WINAPI CreateFileW(LPCWSTR, DWORD, DWORD, LPVOID, DWORD, DWORD, HANDLE);
BOOL   WINAPI ReadFile(HANDLE, LPVOID, DWORD, DWORD*, LPVOID);
BOOL   WINAPI CloseHandle(HANDLE);
DWORD  WINAPI GetFileSize(HANDLE, DWORD*);
BOOL   WINAPI GetFileSizeEx(HANDLE, LARGE_INTEGER*);

// Win32 critical section (ime/session_store.cpp, ui/ime_ui.cpp).
void WINAPI InitializeCriticalSection(CRITICAL_SECTION*);
void WINAPI DeleteCriticalSection(CRITICAL_SECTION*);
void WINAPI EnterCriticalSection(CRITICAL_SECTION*);
void WINAPI LeaveCriticalSection(CRITICAL_SECTION*);

// Caret / cursor anchoring (ui/ime_ui.cpp).
HWND WINAPI GetFocus(void);
struct GUITHREADINFO {
    DWORD cbSize;
    DWORD flags;
    HWND hwndActive;
    HWND hwndFocus;
    HWND hwndCapture;
    HWND hwndMenuOwner;
    HWND hwndMoveSize;
    HWND hwndCaret;
    RECT rcCaret;
};
BOOL WINAPI GetGUIThreadInfo(DWORD, GUITHREADINFO*);
BOOL WINAPI GetCaretPos(POINT*);
BOOL WINAPI GetCursorPos(POINT*);
BOOL WINAPI ClientToScreen(HWND, POINT*);
BOOL WINAPI ScreenToClient(HWND, POINT*);
int  WINAPI GetSystemMetrics(int);

// Window + GDI surface (ui/*.cpp).
HWND     WINAPI CreateWindowExW(DWORD, LPCWSTR, LPCWSTR, DWORD, int, int, int,
                                int, HWND, HMENU, HINSTANCE, LPVOID);
BOOL     WINAPI DestroyWindow(HWND);
BOOL     WINAPI ShowWindow(HWND, int);
BOOL     WINAPI SetWindowPos(HWND, HWND, int, int, int, int, UINT);
LONG_PTR WINAPI GetWindowLongPtrW(HWND, int);
LONG_PTR WINAPI SetWindowLongPtrW(HWND, int, LONG_PTR);

HDC      WINAPI GetDC(HWND);
int      WINAPI ReleaseDC(HWND, HDC);
HGDIOBJ  WINAPI SelectObject(HDC, HGDIOBJ);
BOOL     WINAPI DeleteObject(HGDIOBJ);
HFONT    WINAPI CreateFontW(int, int, int, int, int, DWORD, DWORD, DWORD,
                            DWORD, DWORD, DWORD, DWORD, DWORD, LPCWSTR);
int      WINAPI GetTextFaceW(HDC, int, LPWSTR);
HDC      WINAPI BeginPaint(HWND, PAINTSTRUCT*);
BOOL     WINAPI EndPaint(HWND, const PAINTSTRUCT*);
BOOL     WINAPI GetClientRect(HWND, RECT*);
int      WINAPI FillRect(HDC, const RECT*, HBRUSH);
HBRUSH   WINAPI CreateSolidBrush(COLORREF);
HPEN     WINAPI CreatePen(int, int, COLORREF);
BOOL     WINAPI Rectangle(HDC, int, int, int, int);
BOOL     WINAPI Ellipse(HDC, int, int, int, int);
BOOL     WINAPI MoveToEx(HDC, int, int, POINT*);
BOOL     WINAPI LineTo(HDC, int, int);
HGDIOBJ  WINAPI GetStockObject(int);
int      WINAPI SetBkMode(HDC, int);
COLORREF WINAPI SetTextColor(HDC, COLORREF);
BOOL     WINAPI TextOutW(HDC, int, int, LPCWSTR, int);
BOOL     WINAPI GetTextExtentPoint32W(HDC, LPCWSTR, int, SIZE*);
BOOL     WINAPI InvalidateRect(HWND, const RECT*, BOOL);
int      WINAPI SaveDC(HDC);
BOOL     WINAPI RestoreDC(HDC, int);
int      WINAPI ExcludeClipRect(HDC, int, int, int, int);
HWND     WINAPI GetWindow(HWND, UINT);
int      WINAPI MapWindowPoints(HWND, HWND, POINT*, UINT);
DWORD    WINAPI GetTickCount(void);
BOOL     WINAPI UpdateWindow(HWND);
HBITMAP  WINAPI CreateCompatibleBitmap(HDC, int, int);
BOOL     WINAPI BitBlt(HDC, int, int, int, int, HDC, int, int, DWORD);
BOOL     WINAPI Polygon(HDC, const POINT*, int);

// Soft-keyboard: poll physical key state and send virtual key events for the
// function keys. Values/behaviour are irrelevant to a syntax-only check.
int      WINAPI GetKeyState(int);
int      WINAPI GetAsyncKeyState(int);
VOID     WINAPI keybd_event(BYTE, BYTE, DWORD, DWORD_PTR);
UINT_PTR WINAPI SetTimer(HWND, UINT_PTR, UINT, void*);
BOOL     WINAPI KillTimer(HWND, UINT_PTR);

// Device contexts for GDI text measurement (toolbar width). The old glyph
// probe is gone: visibility is a build-time tier bit in the dat now (FR-4).
HDC      WINAPI CreateCompatibleDC(HDC);
BOOL     WINAPI DeleteDC(HDC);

// Work area for the floating toolbar (ui/toolbar.cpp).
BOOL     WINAPI SystemParametersInfoW(UINT, UINT, LPVOID, UINT);

// M6/P9: dialogs, child controls and message passing (settings dialog,
// toolbar/soft-keyboard buttons). Values/behaviour are irrelevant to a
// syntax-only check; the real build uses <windows.h>.
LRESULT  WINAPI SendMessageW(HWND, UINT, WPARAM, LPARAM);
// DEF-030: Firefox answers IMR_QUERYCHARPOSITION via WM_IME_REQUEST and the
// anchor probe calls SendMessageTimeoutW to keep a hung app from blocking keys.
#define WM_IME_REQUEST   0x0288
#define SMTO_BLOCK       0x0001
#define SMTO_ABORTIFHUNG 0x0002
LRESULT  WINAPI SendMessageTimeoutW(HWND, UINT, WPARAM, LPARAM, UINT, UINT,
                                    DWORD_PTR*);
BOOL     WINAPI PostMessageW(HWND, UINT, WPARAM, LPARAM);
int      WINAPI GetWindowTextW(HWND, LPWSTR, int);
int      WINAPI GetDlgItemTextW(HWND, int, LPWSTR, int);
BOOL     WINAPI SetDlgItemTextW(HWND, int, LPCWSTR);
BOOL     WINAPI SetWindowTextW(HWND, LPCWSTR);
BOOL     WINAPI AdjustWindowRectEx(RECT*, DWORD, BOOL, DWORD);
BOOL     WINAPI EnumChildWindows(HWND, BOOL (CALLBACK*)(HWND, LPARAM), LPARAM);
HWND     WINAPI GetDlgItem(HWND, int);
BOOL     WINAPI EnableWindow(HWND, BOOL);
HWND     WINAPI SetFocus(HWND);
BOOL     WINAPI MoveWindow(HWND, int, int, int, int, BOOL);
HWND     WINAPI GetParent(HWND);
BOOL     WINAPI IsWindowVisible(HWND);
BOOL     WINAPI IsWindow(HWND);
BOOL     WINAPI GetWindowRect(HWND, RECT*);
HWND     WINAPI SetCapture(HWND);
BOOL     WINAPI ReleaseCapture(void);
INT_PTR  WINAPI DialogBoxParamW(HINSTANCE, LPCWSTR, HWND,
                                LRESULT (CALLBACK*)(HWND, UINT, WPARAM, LPARAM),
                                LPARAM);
BOOL     WINAPI EndDialog(HWND, INT_PTR);
BOOL     WINAPI GetMessageW(MSG*, HWND, UINT, UINT);
BOOL     WINAPI TranslateMessage(const MSG*);
LRESULT  WINAPI DispatchMessageW(const MSG*);
VOID     WINAPI PostQuitMessage(int);
#define WM_QUIT 0x0012

// Toolbar right-click menu (P9). Real values come from winuser.h.
#define MF_STRING       0x00000000L
#define MF_SEPARATOR    0x00000800L
#define TPM_RETURNCMD   0x0100L
#define TPM_BOTTOMALIGN 0x0020L
HMENU    WINAPI CreatePopupMenu(void);
BOOL     WINAPI AppendMenuW(HMENU, UINT, UINT_PTR, LPCWSTR);
UINT     WINAPI TrackPopupMenu(HMENU, UINT, int, int, int, HWND, const RECT*);
BOOL     WINAPI DestroyMenu(HMENU);

// Start-menu shortcut + hidden settings host (M6 third entry).
#define CREATE_ALWAYS   2u
#define FILE_SHARE_WRITE 0x00000002u
#define CREATE_NEW      1u
#define OPEN_ALWAYS     4u
#define TRUNCATE_EXISTING 5u
#define FILE_END        2
#define ERROR_FILE_NOT_FOUND 2u
#define ERROR_PATH_NOT_FOUND 3u
#define ERROR_NO_MORE_FILES  18u
#define ERROR_NO_MORE_ITEMS  259u
#define ERROR_INSUFFICIENT_BUFFER 122u
#define FORMAT_MESSAGE_FROM_SYSTEM 0x00001000u
#define FORMAT_MESSAGE_IGNORE_INSERTS 0x00000200u
#define LANG_USER_DEFAULT 0x0400u
#define FILE_ATTRIBUTE_DIRECTORY 0x00000010u
DWORD    WINAPI GetEnvironmentVariableW(LPCWSTR, LPWSTR, DWORD);
BOOL     WINAPI CreateDirectoryW(LPCWSTR, LPVOID);
DWORD    WINAPI FormatMessageW(DWORD, LPCVOID, DWORD, DWORD, LPWSTR, DWORD, void*);
DWORD    WINAPI SetFilePointer(HANDLE, LONG, LONG*, DWORD);
BOOL     WINAPI WriteFile(HANDLE, LPCVOID, DWORD, DWORD*, LPVOID);
BOOL     WINAPI FlushFileBuffers(HANDLE);

LSTATUS WINAPI RegCreateKeyExW(HKEY, LPCWSTR, DWORD, LPWSTR, DWORD, REGSAM,
                               LPVOID, HKEY*, DWORD*);
LSTATUS WINAPI RegOpenKeyExW(HKEY, LPCWSTR, DWORD, REGSAM, HKEY*);
LSTATUS WINAPI RegQueryValueExW(HKEY, LPCWSTR, DWORD*, DWORD*, LPBYTE, DWORD*);
LSTATUS WINAPI RegSetValueExW(HKEY, LPCWSTR, DWORD, DWORD, const BYTE*, DWORD);
LSTATUS WINAPI RegDeleteKeyW(HKEY, LPCWSTR);
LSTATUS WINAPI RegDeleteValueW(HKEY, LPCWSTR);
LSTATUS WINAPI RegEnumValueW(HKEY, DWORD, LPWSTR, DWORD*, DWORD*, DWORD*, LPBYTE, DWORD*);
LSTATUS WINAPI RegCloseKey(HKEY);

}  // extern "C"
