// RosPinyin - Simplified Chinese pinyin IME for ReactOS
// SPDX-License-Identifier: MIT
//
// See settings_dialog.h. Windows-only; verified by the MinGW cross-build and
// the host syntax stub (no real GUI on the Linux build host). Final visual
// acceptance is owner-side on the 6081 guest.

#include "settings_dialog.h"

#include <windows.h>

#include <cstdint>
#include <string>

namespace imfw {
namespace ui {
namespace {

constexpr wchar_t kDialogClass[] = L"RosPinyinSettingsDlg";
constexpr int kDialogWidth = 340;
constexpr int kDialogHeight = 420;
constexpr int kMargin = 12;
constexpr int kRowHeight = 24;

// Control ids. S2 R4 / R11 (owner 2026-12-01): the dialog keeps ONLY
// preferences the toolbar cannot express. ID_FULLWIDTH, ID_SENTENCE and
// (since R11) ID_ENG_PUNCT were removed -- those toggles live on the toolbar
// icons Width, Sentence and Punctuation. Duplicating them here was the source
// of the width/punctuation confusion and made the two entry points disagree.
enum ControlId {
    ID_CANDIDATE_COUNT = 100,
    ID_PAGE_KEYS,
    ID_LAYOUT,
    ID_FONT_SIZE,
    ID_CANDIDATE_COLOR,
    ID_OK,
    ID_CANCEL,
    // Deferred (disabled placeholders).
    ID_DEF_FIRST = 200,
    ID_DEF_SHUANGPIN = ID_DEF_FIRST,
    ID_DEF_U_MODE,
    ID_DEF_V_MODE,
    ID_DEF_PHRASE,
    ID_DEF_TRAD,
    ID_DEF_IMPORT_EXPORT,
    ID_DEF_CORRECTION,
    ID_DEF_FUZZY,
};

struct DialogState {
    Settings* settings;
    bool committed;
};

HWND add_control(HWND parent, const wchar_t* cls, const wchar_t* text,
                 DWORD style, int id, int x, int y, int w, int h) {
    HWND child = CreateWindowExW(0, cls, text,
                                 WS_CHILD | WS_VISIBLE | style,
                                 x, y, w, h, parent,
                                 reinterpret_cast<HMENU>(static_cast<std::uintptr_t>(id)),
                                 nullptr, nullptr);
    return child;
}

HWND add_label(HWND parent, const wchar_t* text, int x, int y, int w) {
    // IDC_STATIC lives in resource.h; -1 is its Win32 value and avoids
    // pulling a resource header into a UI TU that has no dialog resource.
    return add_control(parent, L"Static", text, SS_LEFT, -1,
                       x, y, w, kRowHeight);
}

HWND add_check(HWND parent, const wchar_t* text, int id, int y, bool checked) {
    HWND box = add_control(parent, L"Button", text, BS_AUTOCHECKBOX, id,
                           kMargin, y, kDialogWidth - 2 * kMargin, kRowHeight);
    SendMessageW(box, BM_SETCHECK,
                 checked ? BST_CHECKED : BST_UNCHECKED, 0);
    return box;
}

HWND add_combo(HWND parent, int id, int y, const wchar_t* const* items,
               int count, int selected) {
    HWND combo = add_control(parent, L"ComboBox", L"",
                             CBS_DROPDOWNLIST | CBS_HASSTRINGS, id,
                             kMargin + 96, y, 180, kRowHeight * 5);
    for (int i = 0; i < count; ++i) {
        SendMessageW(combo, CB_ADDSTRING, 0,
                     reinterpret_cast<LPARAM>(items[i]));
    }
    SendMessageW(combo, CB_SETCURSEL, selected, 0);
    return combo;
}

int combo_selection(HWND dlg, int id) {
    HWND combo = GetDlgItem(dlg, id);
    if (combo == nullptr) return 0;
    const int sel = static_cast<int>(SendMessageW(combo, CB_GETCURSEL, 0, 0));
    return sel < 0 ? 0 : sel;
}

int number_field(HWND dlg, int id) {
    wchar_t buf[32] = {};
    GetDlgItemTextW(dlg, id, buf, 32);
    int value = 0;
    for (int i = 0; buf[i] != L'\0'; ++i) {
        if (buf[i] < L'0' || buf[i] > L'9') return -1;
        value = value * 10 + (buf[i] - L'0');
    }
    return value;
}

void collect(HWND dlg, Settings& out) {
    // Candidate count: 0->3, 1->5, 2->9 (default).
    static constexpr int kCounts[] = {3, 5, 9};
    const int ci = combo_selection(dlg, ID_CANDIDATE_COUNT);
    out.candidate_count = static_cast<std::size_t>(
        kCounts[ci >= 0 && ci < 3 ? ci : 2]);

    // Page keys: 0 default, 1 comma/period, 2 dash/equal.
    out.page_keys = static_cast<PageKeys>(combo_selection(dlg, ID_PAGE_KEYS));
    out.candidate_layout = static_cast<CandidateLayout>(
        combo_selection(dlg, ID_LAYOUT));

    // S2 R4 / R11: fullwidth, sentence_enabled and force_english_punctuation
    // are NOT edited here -- the toolbar icons Width, Sentence and Punctuation
    // own them. Their values are left untouched in `out` (which arrived as
    // `load_settings()`), so OK never silently resets a toolbar choice.

    const int font_size = number_field(dlg, ID_FONT_SIZE);
    if (font_size >= 8 && font_size <= 72) out.ui_font_size = font_size;
    const int color = number_field(dlg, ID_CANDIDATE_COLOR);
    if (color >= 0 && color <= 0x00FFFFFF) {
        out.candidate_color = static_cast<std::uint32_t>(color);
    }
}

LRESULT CALLBACK dialog_proc(HWND dlg, UINT msg, WPARAM wp, LPARAM lp) {
    DialogState* state = reinterpret_cast<DialogState*>(
        static_cast<std::uintptr_t>(GetWindowLongPtrW(dlg, GWLP_USERDATA)));
    switch (msg) {
    case WM_CREATE: {
        int y = kMargin;
        add_label(dlg, L"每行候选数:", kMargin, y + 4, 96);
        static const wchar_t* counts[] = {L"3", L"5", L"9"};
        // CreateWindowExW receives DialogState*, NOT Settings*: the state owns
        // the pointer to the value object so USERDATA and CREATE params agree.
        const DialogState* create_state = reinterpret_cast<const DialogState*>(
            reinterpret_cast<const CREATESTRUCTW*>(lp)->lpCreateParams);
        const Settings& s = *create_state->settings;
        add_combo(dlg, ID_CANDIDATE_COUNT, y, counts, 3,
                  s.candidate_count == 3 ? 0 : (s.candidate_count == 5 ? 1 : 2));
        y += kRowHeight;

        add_label(dlg, L"翻页键:", kMargin, y + 4, 96);
        static const wchar_t* pages[] = {L"-/= ,/.", L",/.", L"-/="};
        add_combo(dlg, ID_PAGE_KEYS, y, pages, 3,
                  static_cast<int>(s.page_keys));
        y += kRowHeight;

        // S2 R4 / R11: no 全角 / 整句 / 中英标点 checkbox -- all three are
        // toolbar icons now, and a second entry point would let the dialog
        // and the strip disagree about the same persisted field.

        add_label(dlg, L"候选排列:", kMargin, y + 4, 96);
        static const wchar_t* layouts[] = {L"横排", L"纵排"};
        add_combo(dlg, ID_LAYOUT, y, layouts, 2,
                  static_cast<int>(s.candidate_layout));
        y += kRowHeight;

        add_label(dlg, L"界面字号:", kMargin, y + 4, 96);
        wchar_t size_buf[16] = {};
        // Itoa-free: tiny local decimal writer.
        {
            int v = static_cast<int>(s.ui_font_size), n = 0;
            if (v == 0) { size_buf[n++] = L'0'; }
            while (v > 0) { size_buf[n++] = static_cast<wchar_t>(L'0' + v % 10); v /= 10; }
            for (int i = 0; i < n / 2; ++i) {
                wchar_t t = size_buf[i]; size_buf[i] = size_buf[n - 1 - i];
                size_buf[n - 1 - i] = t;
            }
            size_buf[n] = L'\0';
        }
        add_control(dlg, L"Edit", size_buf, ES_LEFT | ES_AUTOHSCROLL | WS_BORDER,
                    ID_FONT_SIZE, kMargin + 96, y, 180, kRowHeight);
        y += kRowHeight;

        add_label(dlg, L"候选颜色(0xRRGGBB):", kMargin, y + 4, 200);
        wchar_t color_buf[16] = {};
        {
            const unsigned v = s.candidate_color;
            const wchar_t* hex = L"0123456789ABCDEF";
            for (int i = 7; i >= 0; --i) {
                color_buf[7 - i] = hex[(v >> (i * 4)) & 0xF];
            }
            color_buf[8] = L'\0';
        }
        add_control(dlg, L"Edit", color_buf, ES_LEFT | ES_AUTOHSCROLL | WS_BORDER,
                    ID_CANDIDATE_COLOR, kMargin + 200, y, 76, kRowHeight);
        y += kRowHeight + 8;

        add_label(dlg, L"以下功能待排期（本轮不可用）:", kMargin, y, 300);
        y += kRowHeight;
        static const wchar_t* deferred[] = {
            L"双拼", L"u 模式笔画", L"v 模式符号", L"自定义短语",
            L"简繁字符集", L"导入/导出词库", L"拼音纠错", L"模糊音",
        };
        for (int i = 0; i < 8; ++i) {
            HWND box = add_check(dlg, deferred[i], ID_DEF_FIRST + i, y, false);
            EnableWindow(box, FALSE);  // disabled placeholder, no fake switch
            y += kRowHeight / 2 + 4;
        }

        add_control(dlg, L"Button", L"确定", BS_DEFPUSHBUTTON, ID_OK,
                    kDialogWidth - 176, y + 8, 76, kRowHeight);
        add_control(dlg, L"Button", L"取消", BS_PUSHBUTTON, ID_CANCEL,
                    kDialogWidth - 88, y + 8, 76, kRowHeight);
        return 0;
    }
    case WM_COMMAND: {
        const int id = static_cast<int>(LOWORD(wp));
        if (id == ID_OK) {
            DialogState* st = reinterpret_cast<DialogState*>(
                static_cast<std::uintptr_t>(GetWindowLongPtrW(dlg, GWLP_USERDATA)));
            if (st != nullptr && st->settings != nullptr) {
                collect(dlg, *st->settings);
                st->committed = true;
            }
            DestroyWindow(dlg);
            return 0;
        }
        if (id == ID_CANCEL) {
            DestroyWindow(dlg);
            return 0;
        }
        return 0;
    }
    case WM_CLOSE:
        DestroyWindow(dlg);
        return 0;
    default:
        return DefWindowProcW(dlg, msg, wp, lp);
    }
}

}  // namespace

bool show_settings_dialog(HINSTANCE inst, HWND parent, Settings* inout) {
    if (inout == nullptr || inst == nullptr) return false;

    // Register our OWN window class so dialog_proc is the WndProc. The shared
    // ui_window registry installs its own static proc and cannot be reused for
    // a dialog that needs WM_COMMAND handling here.
    static bool registered = false;
    if (!registered) {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(WNDCLASSEXW);
        wc.lpfnWndProc = &dialog_proc;
        wc.hInstance = inst;
        wc.lpszClassName = kDialogClass;
        wc.hbrBackground = reinterpret_cast<HBRUSH>(GetStockObject(LTGRAY_BRUSH));
        if (RegisterClassExW(&wc) == 0) return false;
        registered = true;
    }

    DialogState state{inout, false};
    HWND dlg = CreateWindowExW(
        WS_EX_DLGMODALFRAME, kDialogClass, L"RosPinyin 设置",
        WS_CAPTION | WS_SYSMENU | WS_POPUP,
        CW_USEDEFAULT, CW_USEDEFAULT, kDialogWidth, kDialogHeight,
        parent, nullptr, inst, &state);
    if (dlg == nullptr) return false;
    SetWindowLongPtrW(dlg, GWLP_USERDATA,
                      reinterpret_cast<LONG_PTR>(&state));
    ShowWindow(dlg, SW_SHOW);

    // Local modal loop: pump until the dialog destroys itself.
    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (msg.hwnd == nullptr || !IsWindowVisible(dlg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
            // The dialog may have been destroyed by this message.
            if (!IsWindow(dlg)) break;
            continue;
        }
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
        if (!IsWindow(dlg)) break;
    }
    return state.committed;
}

}  // namespace ui
}  // namespace imfw
