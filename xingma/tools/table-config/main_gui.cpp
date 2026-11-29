// RosXingMa - shape-code IME for ReactOS
// SPDX-License-Identifier: MIT
//
// rosingma-config.exe: native Win32 code-table manager. Reading goes straight
// through the shared registry backend; every write is delegated to
// rosingma-table.exe so there is only one writer implementation.

#include <windows.h>
#include <commdlg.h>

#include <roxingma/table_registry.hpp>
#include <roxingma/table_registry_win.hpp>

#include "gui_version.h"

#include <cstdio>
#include <string>
#include <vector>

namespace config = roxingma::config;

namespace {

constexpr int kIdImport = 1001;
constexpr int kIdActivate = 1002;
constexpr int kIdRefresh = 1003;
constexpr int kIdRename = 1004;
constexpr int kIdRemove = 1005;
constexpr int kIdDetails = 1006;
constexpr int kIdDiagnose = 1007;
constexpr int kIdList = 1008;
constexpr int kIdCurrent = 1009;
constexpr int kIdStatus = 1010;
constexpr int kIdVersion = 1011;
constexpr int kIdHint = 1012;
constexpr int kIdNameEdit = 200;

HINSTANCE g_instance = nullptr;
HWND g_main = nullptr;
HWND g_list = nullptr;
HWND g_current = nullptr;
HWND g_status = nullptr;
std::wstring g_cli_path;
std::vector<std::string> g_ids;

std::wstring wide(const std::string& utf8) {
    if (utf8.empty()) return {};
    const int length = MultiByteToWideChar(
        CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
    if (length <= 0) return {};
    std::wstring out(static_cast<std::size_t>(length), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8.data(),
                        static_cast<int>(utf8.size()), &out[0], length);
    return out;
}

void set_status(const std::wstring& text) {
    if (g_status != nullptr) SetWindowTextW(g_status, text.c_str());
}

std::wstring module_dir() {
    wchar_t buffer[MAX_PATH + 1] = {};
    const DWORD length = GetModuleFileNameW(nullptr, buffer, MAX_PATH);
    if (length == 0 || length >= MAX_PATH) return {};
    const std::wstring full(buffer, length);
    const std::size_t slash = full.find_last_of(L"\\/");
    return slash == std::wstring::npos ? std::wstring() : full.substr(0, slash);
}

std::wstring bytes_to_wide(const std::string& bytes) {
    if (bytes.empty()) return {};
    UINT code_page = CP_UTF8;
    int length = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS,
                                     bytes.data(),
                                     static_cast<int>(bytes.size()), nullptr, 0);
    if (length <= 0) {
        code_page = CP_ACP;
        length = MultiByteToWideChar(code_page, 0, bytes.data(),
                                     static_cast<int>(bytes.size()), nullptr, 0);
    }
    if (length <= 0) return {};
    std::wstring out(static_cast<std::size_t>(length), L'\0');
    MultiByteToWideChar(code_page, 0, bytes.data(),
                        static_cast<int>(bytes.size()), &out[0], length);
    return out;
}

struct CliResult {
    int code = -1;
    std::wstring output;
};

CliResult run_cli(const std::wstring& arguments) {
    CliResult result;
    if (g_cli_path.empty()) return result;
    std::wstring command = L"\"" + g_cli_path + L"\" " + arguments;
    std::vector<wchar_t> mutable_command(command.begin(), command.end());
    mutable_command.push_back(L'\0');

    SECURITY_ATTRIBUTES attributes{};
    attributes.nLength = sizeof(attributes);
    attributes.bInheritHandle = TRUE;
    HANDLE read_handle = nullptr;
    HANDLE write_handle = nullptr;
    if (!CreatePipe(&read_handle, &write_handle, &attributes, 0)) return result;
    SetHandleInformation(read_handle, HANDLE_FLAG_INHERIT, 0);

    STARTUPINFOW startup{};
    PROCESS_INFORMATION process{};
    startup.cb = sizeof(startup);
    startup.dwFlags = STARTF_USESTDHANDLES;
    startup.hStdOutput = write_handle;
    startup.hStdError = write_handle;
    startup.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
    const BOOL started =
        CreateProcessW(g_cli_path.c_str(), mutable_command.data(), nullptr,
                       nullptr, TRUE, CREATE_NO_WINDOW, nullptr, nullptr,
                       &startup, &process);
    CloseHandle(write_handle);
    if (!started) {
        CloseHandle(read_handle);
        return result;
    }

    std::string bytes;
    char buffer[1024];
    DWORD read = 0;
    while (ReadFile(read_handle, buffer, sizeof(buffer), &read, nullptr) &&
           read > 0) {
        bytes.append(buffer, read);
    }
    CloseHandle(read_handle);
    WaitForSingleObject(process.hProcess, INFINITE);
    DWORD code = 1;
    (void)GetExitCodeProcess(process.hProcess, &code);
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    result.code = static_cast<int>(code);
    result.output = bytes_to_wide(bytes);
    return result;
}

std::wstring result_text(const std::wstring& action, const CliResult& result) {
    return action + (result.code == 0 ? L"完成。" : L"失败。") +
           L"（错误码 " + std::to_wstring(result.code) + L"）";
}

void show_result(const std::wstring& action, const CliResult& result) {
    set_status(result_text(action, result));
    std::wstring message = result_text(action, result);
    if (!result.output.empty()) message += L"\n\n" + result.output;
    MessageBoxW(g_main, message.c_str(), L"RosXingMa 码表管理",
                result.code == 0 ? MB_OK | MB_ICONINFORMATION
                                 : MB_OK | MB_ICONERROR);
}

// --- lightweight modal input box -----------------------------------------

struct InputState {
    std::wstring initial;
    std::wstring text;
    bool accepted = false;
};

bool g_input_done = false;

LRESULT CALLBACK input_proc(HWND hwnd, UINT message, WPARAM wparam,
                            LPARAM lparam) {
    switch (message) {
        case WM_CREATE: {
            auto* state = reinterpret_cast<InputState*>(
                reinterpret_cast<CREATESTRUCTW*>(lparam)->lpCreateParams);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA,
                              reinterpret_cast<LONG_PTR>(state));
            CreateWindowExW(0, L"STATIC", L"请输入：",
                            WS_CHILD | WS_VISIBLE | SS_LEFT, 14, 14, 380, 22,
                            hwnd, nullptr, nullptr, nullptr);
            CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", state->initial.c_str(),
                            WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
                            14, 40, 382, 26, hwnd,
                            reinterpret_cast<HMENU>(kIdNameEdit), nullptr,
                            nullptr);
            CreateWindowExW(0, L"BUTTON", L"确定",
                            WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON |
                                WS_TABSTOP,
                            210, 82, 90, 28, hwnd,
                            reinterpret_cast<HMENU>(IDOK), nullptr, nullptr);
            CreateWindowExW(0, L"BUTTON", L"取消",
                            WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON | WS_TABSTOP,
                            310, 82, 86, 28, hwnd,
                            reinterpret_cast<HMENU>(IDCANCEL), nullptr,
                            nullptr);
            return 0;
        }
        case WM_COMMAND:
            if (LOWORD(wparam) == IDOK || LOWORD(wparam) == IDCANCEL) {
                if (LOWORD(wparam) == IDOK) {
                    auto* state = reinterpret_cast<InputState*>(
                        GetWindowLongPtrW(hwnd, GWLP_USERDATA));
                    wchar_t buffer[1024] = {};
                    GetWindowTextW(GetDlgItem(hwnd, kIdNameEdit), buffer, 1024);
                    if (state != nullptr) {
                        state->text = buffer;
                        state->accepted = true;
                    }
                }
                DestroyWindow(hwnd);
                return 0;
            }
            return 0;
        case WM_DESTROY:
            g_input_done = true;
            return 0;
    }
    return DefWindowProcW(hwnd, message, wparam, lparam);
}

bool input_box(const std::wstring& title, const std::wstring& initial,
               std::wstring& out) {
    static bool registered = false;
    if (!registered) {
        WNDCLASSW window_class{};
        window_class.style = CS_HREDRAW | CS_VREDRAW;
        window_class.lpfnWndProc = input_proc;
        window_class.hInstance = g_instance;
        window_class.hbrBackground =
            reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
        window_class.lpszClassName = L"RosXingMaConfigInput";
        if (!RegisterClassW(&window_class)) return false;
        registered = true;
    }
    InputState state;
    state.initial = initial;
    HWND hwnd = CreateWindowExW(
        WS_EX_DLGMODALFRAME, L"RosXingMaConfigInput", title.c_str(),
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU, CW_USEDEFAULT, CW_USEDEFAULT,
        420, 150, g_main, nullptr, g_instance, &state);
    if (hwnd == nullptr) return false;
    EnableWindow(g_main, FALSE);
    g_input_done = false;
    ShowWindow(hwnd, SW_SHOW);
    UpdateWindow(hwnd);
    MSG message{};
    while (!g_input_done && GetMessageW(&message, nullptr, 0, 0)) {
        if (IsDialogMessageW(hwnd, &message)) continue;
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    EnableWindow(g_main, TRUE);
    if (state.accepted) out = state.text;
    return state.accepted;
}

// --- commands -------------------------------------------------------------

void refresh_list() {
    if (g_list == nullptr) return;
    SendMessageW(g_list, LB_RESETCONTENT, 0, 0);
    g_ids.clear();

    config::Win32TableStore store;
    config::UserSettings settings;
    (void)store.load_settings(settings);
    std::vector<config::TableRecord> records;
    for (const auto& id : store.list_ids()) {
        config::TableRecord record;
        if (store.load_table(id, record)) records.push_back(record);
    }
    config::sort_records(records);

    for (const auto& record : records) {
        std::wstring line = wide(record.id) + L"  |  " + wide(record.name) +
                            L"  |  码长 " +
                            std::to_wstring(record.max_code_len) +
                            L"  |  条目 " +
                            std::to_wstring(record.entry_count) +
                            (record.id == settings.active_table ? L"  [生效]"
                                                                : L"");
        SendMessageW(g_list, LB_ADDSTRING, 0,
                     reinterpret_cast<LPARAM>(line.c_str()));
        g_ids.push_back(record.id);
    }
    SetWindowTextW(g_current,
                   (L"当前生效：" +
                    (settings.active_table.empty()
                         ? std::wstring(L"(无)")
                         : wide(settings.active_table)))
                       .c_str());
    set_status(records.empty()
                   ? L"尚无码表。本输入法不附带码表，请导入您合法持有的码表。"
                   : L"已加载 " + std::to_wstring(records.size()) + L" 张表。");
}

std::string selected_id() {
    if (g_list == nullptr) return {};
    const int index = static_cast<int>(SendMessageW(g_list, LB_GETCURSEL, 0, 0));
    if (index < 0 || index >= static_cast<int>(g_ids.size())) return {};
    return g_ids[static_cast<std::size_t>(index)];
}

void require_selection() {
    set_status(L"请先在列表中选择一张表。");
}

void do_import() {
    wchar_t file[MAX_PATH] = {};
    OPENFILENAMEW options{};
    options.lStructSize = sizeof(options);
    options.hwndOwner = g_main;
    // 0.0.16: zip data packs are the only import unit; pack.ini supplies the
    // display name, so no manual name field is needed.
    options.lpstrFilter =
        L"码表数据包 (*.zip)\0*.zip\0"
        L"所有文件 (*.*)\0*.*\0\0";
    options.lpstrFile = file;
    options.nMaxFile = MAX_PATH;
    options.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
    if (!GetOpenFileNameW(&options)) return;

    std::wstring path = file;
    std::wstring lower_path = path;
    for (wchar_t& ch : lower_path) {
        if (ch >= L'A' && ch <= L'Z') ch = ch - L'A' + L'a';
    }
    if (lower_path.size() < 4 ||
        lower_path.compare(lower_path.size() - 4, 4, L".zip") != 0) {
        MessageBoxW(g_main,
                    L"仅支持 zip 打包格式的码表；csv/tsv/txt 裸码表不再支持导入。",
                    L"RosXingMa 码表管理", MB_OK | MB_ICONWARNING);
        return;
    }
    const std::wstring consent =
        L"所选文件是第三方码表数据包。\n\n"
        L"安装将校验包内 SHA-256、许可声明与全部头信息，并把该码表设为当前表。"
        L"请确认您已阅读并接受数据包的第三方许可条款。\n\n"
        L"是否继续安装？";
    if (MessageBoxW(g_main, consent.c_str(), L"第三方码表授权",
                    MB_YESNO | MB_ICONQUESTION) != IDYES) {
        return;
    }
    const CliResult result = run_cli(L"pack install \"" + path +
                                     L"\" --accept-third-party-license");
    show_result(L"导入", result);
    refresh_list();
}

void do_activate() {
    const std::string id = selected_id();
    if (id.empty()) return require_selection();
    show_result(L"切换", run_cli(L"activate " + wide(id)));
    refresh_list();
}

void do_rename() {
    const std::string id = selected_id();
    if (id.empty()) return require_selection();
    std::wstring name;
    if (!input_box(L"重命名码表", wide(id), name)) return;
    if (name.empty()) {
        set_status(L"名称不能为空。");
        return;
    }
    show_result(L"重命名", run_cli(L"rename " + wide(id) + L" \"" + name +
                                   L"\""));
    refresh_list();
}

void do_remove() {
    const std::string id = selected_id();
    if (id.empty()) return require_selection();
    const std::wstring question = L"确定移除码表 " + wide(id) +
                                  L"？\n用户数据与报告不会被删除。";
    if (MessageBoxW(g_main, question.c_str(), L"RosXingMa 码表管理",
                    MB_YESNO | MB_ICONQUESTION) != IDYES) {
        return;
    }
    show_result(L"移除", run_cli(L"remove " + wide(id) + L" --force"));
    refresh_list();
}

void do_details() {
    const std::string id = selected_id();
    if (id.empty()) return require_selection();
    config::Win32TableStore store;
    config::TableRecord record;
    if (!store.load_table(id, record)) {
        set_status(L"读取详情失败：" + wide(id));
        MessageBoxW(g_main, L"读取码表详情失败，请刷新后重试。",
                    L"RosXingMa 码表管理", MB_OK | MB_ICONERROR);
        return;
    }
    const std::wstring details = wide(config::format_table_details(record));
    set_status(L"详情：" + wide(record.name));
    MessageBoxW(g_main, details.c_str(), L"RosXingMa 码表管理",
                MB_OK | MB_ICONINFORMATION);
}

void do_diagnose() {
    show_result(L"诊断", run_cli(L"diagnose"));
}

LRESULT CALLBACK window_proc(HWND hwnd, UINT message, WPARAM wparam,
                             LPARAM lparam) {
    switch (message) {
        case WM_CREATE: {
            g_main = hwnd;
            const std::wstring version =
                L"版本：" +
                wide(std::string(ROSXINGMA_CONFIG_VERSION_STRING));
            CreateWindowExW(0, L"STATIC", version.c_str(),
                            WS_CHILD | WS_VISIBLE | SS_LEFT, 20, 12, 430, 22,
                            hwnd, reinterpret_cast<HMENU>(kIdVersion), nullptr,
                            nullptr);

            g_current = CreateWindowExW(
                0, L"STATIC", L"当前生效：(无)",
                WS_CHILD | WS_VISIBLE | SS_LEFT, 20, 38, 430, 24, hwnd,
                reinterpret_cast<HMENU>(kIdCurrent), nullptr, nullptr);

            g_list = CreateWindowExW(
                WS_EX_CLIENTEDGE, L"LISTBOX", nullptr,
                WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL |
                    LBS_NOTIFY | LBS_HASSTRINGS,
                20, 68, 430, 190, hwnd, reinterpret_cast<HMENU>(kIdList),
                nullptr, nullptr);

            CreateWindowExW(0, L"BUTTON", L"导入码表…",
                            WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON | WS_TABSTOP,
                            20, 268, 136, 32, hwnd,
                            reinterpret_cast<HMENU>(kIdImport), nullptr,
                            nullptr);
            CreateWindowExW(0, L"BUTTON", L"设为当前",
                            WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON | WS_TABSTOP,
                            166, 268, 136, 32, hwnd,
                            reinterpret_cast<HMENU>(kIdActivate), nullptr,
                            nullptr);
            CreateWindowExW(0, L"BUTTON", L"刷新",
                            WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON | WS_TABSTOP,
                            312, 268, 138, 32, hwnd,
                            reinterpret_cast<HMENU>(kIdRefresh), nullptr,
                            nullptr);

            CreateWindowExW(0, L"BUTTON", L"重命名",
                            WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON | WS_TABSTOP,
                            20, 308, 103, 32, hwnd,
                            reinterpret_cast<HMENU>(kIdRename), nullptr,
                            nullptr);
            CreateWindowExW(0, L"BUTTON", L"移除",
                            WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON | WS_TABSTOP,
                            133, 308, 103, 32, hwnd,
                            reinterpret_cast<HMENU>(kIdRemove), nullptr,
                            nullptr);
            CreateWindowExW(0, L"BUTTON", L"详情",
                            WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON | WS_TABSTOP,
                            246, 308, 103, 32, hwnd,
                            reinterpret_cast<HMENU>(kIdDetails), nullptr,
                            nullptr);
            CreateWindowExW(0, L"BUTTON", L"查看状态",
                            WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON | WS_TABSTOP,
                            359, 308, 91, 32, hwnd,
                            reinterpret_cast<HMENU>(kIdDiagnose), nullptr,
                            nullptr);

            g_status = CreateWindowExW(
                0, L"STATIC", L"", WS_CHILD | WS_VISIBLE | SS_LEFT, 20, 352,
                430, 46, hwnd, reinterpret_cast<HMENU>(kIdStatus), nullptr,
                nullptr);
            CreateWindowExW(
                0, L"STATIC",
                L"提示：本输入法不附带码表，请导入您合法持有的码表。",
                WS_CHILD | WS_VISIBLE | SS_LEFT, 20, 404, 430, 40, hwnd,
                reinterpret_cast<HMENU>(kIdHint), nullptr, nullptr);

            const std::wstring directory = module_dir();
            g_cli_path = directory.empty()
                             ? std::wstring()
                             : directory + L"\\rosxingma-table.exe";
            const bool cli_present = !g_cli_path.empty() &&
                GetFileAttributesW(g_cli_path.c_str()) !=
                    INVALID_FILE_ATTRIBUTES;
            for (const int id : {kIdImport, kIdActivate, kIdRename, kIdRemove,
                                 kIdDetails, kIdDiagnose}) {
                EnableWindow(GetDlgItem(hwnd, id), cli_present ? TRUE : FALSE);
            }
            refresh_list();
            if (!cli_present) {
                set_status(L"未找到 rosingma-table.exe，写操作不可用。请将它与本程序放在同一目录。");
            }
            return 0;
        }
        case WM_COMMAND:
            switch (LOWORD(wparam)) {
                case kIdImport: do_import(); return 0;
                case kIdActivate: do_activate(); return 0;
                case kIdRefresh: refresh_list(); return 0;
                case kIdRename: do_rename(); return 0;
                case kIdRemove: do_remove(); return 0;
                case kIdDetails: do_details(); return 0;
                case kIdDiagnose: do_diagnose(); return 0;
            }
            return 0;
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, message, wparam, lparam);
}

}  // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int show) {
    g_instance = instance;
    WNDCLASSW window_class{};
    window_class.style = CS_HREDRAW | CS_VREDRAW;
    window_class.lpfnWndProc = window_proc;
    window_class.hInstance = instance;
    window_class.hbrBackground =
        reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
    window_class.lpszClassName = L"RosXingMaConfigGUI";
    if (!RegisterClassW(&window_class)) return 1;
    HWND hwnd = CreateWindowExW(
        0, window_class.lpszClassName, L"RosXingMa 码表管理",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
        CW_USEDEFAULT, CW_USEDEFAULT, 480, 470, nullptr, nullptr, instance,
        nullptr);
    if (hwnd == nullptr) return 1;
    ShowWindow(hwnd, show);
    UpdateWindow(hwnd);

    MSG message{};
    while (GetMessageW(&message, nullptr, 0, 0)) {
        if (IsDialogMessageW(hwnd, &message)) continue;
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    return 0;
}
