/* switchlayout.c - activate an installed keyboard layout by KLID.
 *
 * ReactOS 0.4.16's language flyout proved unreliable under QMP injection
 * (menu picks landed on the neighbouring row, and a stale IME toolbar stayed
 * on screen). This helper does exactly what the flyout does internally:
 * load the KLID, bring the target window to the foreground, then post
 * WM_INPUTLANGCHANGEREQUEST to it, and print what the thread ended up with.
 *
 *   switchlayout e0210804              -> foreground window
 *   switchlayout e0210804 Notepad      -> first top-level window whose title
 *                                         contains "Notepad"
 */
#include <windows.h>
#include <stdio.h>
#include <wchar.h>

static HWND g_found = NULL;
static const wchar_t *g_needle = NULL;

static BOOL CALLBACK enum_cb(HWND hwnd, LPARAM lp) {
    (void)lp;
    if (!IsWindowVisible(hwnd)) return TRUE;
    wchar_t title[256];
    if (!GetWindowTextW(hwnd, title, 256)) return TRUE;
    if (wcsstr(title, g_needle)) {
        g_found = hwnd;
        return FALSE;
    }
    return TRUE;
}

int main(int argc, char **argv) {
    if (argc < 2) {
        printf("usage: switchlayout <KLID-hex-8> [window-title-substring]\n");
        return 2;
    }
    wchar_t klid[16];
    int i;
    for (i = 0; i < 8 && argv[1][i]; ++i) klid[i] = (wchar_t)argv[1][i];
    klid[i] = 0;

    HWND target = GetForegroundWindow();
    if (argc >= 3) {
        /* argv[2] is a window CLASS name ("Notepad"). Matching on the title
         * is a trap: the console window's title is the command line itself,
         * which contains whatever string we were looking for. */
        wchar_t cls[128];
        MultiByteToWideChar(CP_ACP, 0, argv[2], -1, cls, 128);
        target = FindWindowW(cls, NULL);
        if (!target) {
            g_needle = cls;
            g_found = NULL;
            EnumWindows(enum_cb, 0);
            target = g_found;
        }
        if (!target) {
            printf("no window of class \"%s\"\n", argv[2]);
            return 1;
        }
        SetForegroundWindow(target);
        Sleep(400);
    }
    if (!target) {
        printf("no target window\n");
        return 1;
    }

    HKL hkl = LoadKeyboardLayoutW(klid, KLF_ACTIVATE);
    if (!hkl) {
        printf("LoadKeyboardLayout(%ls) failed: %lu\n", klid, GetLastError());
        return 1;
    }
    PostMessageW(target, WM_INPUTLANGCHANGEREQUEST, 0, (LPARAM)hkl);
    {
        wchar_t t[256] = {0};
        GetWindowTextW(target, t, 256);
        printf("posted to hwnd=%p title=\"%ls\"\n", (void *)target, t);
    }
    Sleep(800);
    printf("requested %ls -> hkl=%p active=%p\n", klid, (void *)hkl,
           (void *)GetKeyboardLayout(0));
    return 0;
}
