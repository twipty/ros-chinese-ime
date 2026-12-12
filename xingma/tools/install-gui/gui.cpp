// RosXingMa - shape-code IME for ReactOS
// SPDX-License-Identifier: MIT
//
// Self-contained GUI installer. The IME, CLI installer, table CLI and config
// GUI are deflate-compressed RCDATA payloads inflated into a private %TEMP%
// directory;
// every registry write still goes through the CLI. The optional 86 data pack
// is downloaded as a zip only after an explicit checkbox plus consent gate.

#include <windows.h>
#include <shellapi.h>
#include <urlmon.h>

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wtype-limits"
#define MINIZ_IMPLEMENTATION
#define MINIZ_NO_STDIO
#define MINIZ_NO_TIME
#include "miniz.h"
#pragma GCC diagnostic pop

#include <roxingma/install_gui_logic.hpp>
#include <roxingma/sha256.hpp>

#include "pack_source.h"
#include "payload_blob.hpp"
#include "rose_symbol_install.hpp"
#include "version.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace gui = roxingma::installer::gui;
namespace payload = roxingma::installer::payload;

namespace {

constexpr int kIdInstall = 1001;
constexpr int kIdUninstall = 1002;
constexpr int kIdStatus = 1003;
constexpr int kIdAgreement = 1004;
constexpr int kIdViewLicense = 1005;
constexpr int kIdDeleteData = 1006;
constexpr int kIdVersion = 1007;
constexpr int kIdWhatsNew = 1008;
constexpr int kIdStatusText = 1009;
constexpr int kIdTableHint = 1010;
constexpr int kIdFooter = 1011;
constexpr int kIdAttachPack = 1012;

constexpr int kIdRebootLabel = 3001;
constexpr int kIdCancelReboot = 3002;
constexpr UINT kWmRebootDone = WM_APP + 1;

constexpr int kIdPackText = 2001;
constexpr int kIdPackAgree = 2002;
constexpr int kIdPackAccept = 2003;
constexpr int kIdPackCancel = 2004;
constexpr int kIdPackWindow = 2005;

constexpr wchar_t kSetupTitle[] = L"RosXingMa 安装器";
constexpr wchar_t kCliFileName[] = L"install-rosxingma.exe";
constexpr wchar_t kTableCliFileName[] = L"rosxingma-table.exe";
constexpr wchar_t kConfigFileName[] = L"rosxingma-config.exe";
constexpr wchar_t kImeFileName[] = L"rosxingma.ime";

const char kLicenseText[] =
    u8"RosXingMa 形码输入法 · 许可说明\n\n"
    u8"代码与格式规范：MIT License（完整文本见安装目录 LICENSE.txt）。\n"
    u8"可选码表数据包：每个数据包是独立授权单元，随包附 LICENSE 与 NOTICE，"
    u8"导入时须单独确认；本产品对第三方数据不作权利担保。\n"
    u8"用户自行导入的码表：不在 MIT 覆盖范围内，请自行确认授权依据。\n\n"
    u8"默认不附带码表。若勾选附带安装，会在同意第三方许可后优先使用安装器"
    u8"同目录中哈希匹配的码表数据包，否则从远端获取 86 版数据包；"
    u8"失败时给出下载页面，不做后台静默下载。\n";

const char kWhatsNewText[] =
    u8"0.0.17：附带码表优先用安装器同目录的哈希匹配副本（多个不同包逐个导入）；"
    u8"修复配置工具在 ReactOS 上的 msvcrt 入口缺失。\n"
    u8"0.0.16：导入仅接受 zip 数据包且头信息必须齐全。\n"
    u8"0.0.13：86 版数据包启用四码唯一自动上屏；版本戳更新。\n"
    u8"0.0.12：完成重启询问、详情修复、配置工具内嵌与新托盘图标。\n"
    u8"0.0.11：修复安装期重入与步骤中文提示。\n"
    u8"0.0.10：自包含安装器；可选 86 码表远端安装。\n"
    u8"0.0.7：新增图形化安装器，含静态码表安装引导提示。\n"
    u8"0.0.6：命令行安装器、开始菜单与卸载保留用户数据。\n";

// Third-party data notice, reproduced verbatim from packs/shape86/NOTICE.md.
const char kPackNoticeText[] =
    u8"MIT License\n"
    u8"Copyright (c) Kyle Bing\n\n"
    u8"Permission is hereby granted, free of charge, to any person obtaining a "
    u8"copy of this software and associated documentation files (the "
    u8"\"Software\"), to deal in the Software without restriction, including "
    u8"without limitation the rights to use, copy, modify, merge, publish, "
    u8"distribute, sublicense, and/or sell copies of the Software, and to "
    u8"permit persons to whom the Software is furnished to do so, subject to "
    u8"the following conditions:\n\n"
    u8"The above copyright notice and this permission notice shall be "
    u8"included in all copies or substantial portions of the Software.\n\n"
    u8"THE SOFTWARE IS PROVIDED \"AS IS\", WITHOUT WARRANTY OF ANY KIND, "
    u8"EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF "
    u8"MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. "
    u8"IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY "
    u8"CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, "
    u8"TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE "
    u8"SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.\n\n"
    u8"上游权利提示（原文）：\n"
    u8"本表源自「极点五笔」码表。上游维护者于 2026-10-29 将仓库许可改为 "
    u8"MIT，但其仅能许可自身有权部分，更上游的权利完整性未获担保。"
    u8"本数据包按原样提供，不作任何担保。\n\n"
    u8"本数据包是第三方数据，不属于 MIT 授权单元；本项目不对其权利完整性"
    u8"作任何担保。请自行评估是否使用。\n";

HINSTANCE g_instance = nullptr;
HWND g_main_window = nullptr;
HWND g_status = nullptr;
HWND g_install_button = nullptr;
HWND g_uninstall_button = nullptr;
HWND g_status_button = nullptr;
HWND g_agreement_check = nullptr;
HWND g_attach_pack_check = nullptr;
HWND g_delete_data_check = nullptr;
HWND g_view_license_button = nullptr;
HWND g_pack_agree = nullptr;
HWND g_pack_accept = nullptr;
std::wstring g_temp_dir;
std::wstring g_cli_path;
std::wstring g_table_cli_path;
std::wstring g_config_path;
gui::AgreementState g_agreement;
gui::PackConsentState g_pack_consent;
gui::Availability g_available{true, true, true};
gui::BusyState g_busy;
bool g_delete_data = gui::kDeleteUserDataByDefault;
bool g_pack_dialog_done = false;
gui::RebootController g_reboot;
HWND g_reboot_window = nullptr;
HWND g_reboot_label = nullptr;
UINT_PTR g_reboot_timer = 0;
int g_reboot_seconds = gui::kRebootCountdownSeconds;

// SeShutdownPrivilege is required for ExitWindowsEx on NT-family systems.
bool try_reboot() {
    HANDLE token = nullptr;
    if (OpenProcessToken(GetCurrentProcess(),
                         TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &token)) {
        TOKEN_PRIVILEGES privileges{};
        if (LookupPrivilegeValueW(nullptr, L"SeShutdownPrivilege",
                                  &privileges.Privileges[0].Luid)) {
            privileges.PrivilegeCount = 1;
            privileges.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;
            AdjustTokenPrivileges(token, FALSE, &privileges,
                                  sizeof(privileges), nullptr, nullptr);
        }
        CloseHandle(token);
    }
    return ExitWindowsEx(EWX_REBOOT | EWX_FORCEIFHUNG, 0) != FALSE;
}

LRESULT CALLBACK reboot_window_proc(HWND hwnd, UINT message, WPARAM wparam,
                                    LPARAM lparam) {
    switch (message) {
        case WM_CREATE:
            g_reboot_label = CreateWindowExW(
                0, L"STATIC", L"", WS_CHILD | WS_VISIBLE | SS_CENTER, 20, 18,
                340, 36, hwnd,
                reinterpret_cast<HMENU>(kIdRebootLabel), nullptr, nullptr);
            CreateWindowExW(
                0, L"BUTTON", L"取消重启",
                WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON | WS_TABSTOP, 130, 64,
                120, 30, hwnd, reinterpret_cast<HMENU>(kIdCancelReboot),
                nullptr, nullptr);
            return 0;
        case WM_TIMER:
            if (wparam == 1) {
                --g_reboot_seconds;
                if (g_reboot_seconds <= 0) {
                    KillTimer(hwnd, 1);
                    g_reboot_timer = 0;
                    g_reboot.countdown_elapsed();
                    if (g_reboot.reboot_failed()) {
                        MessageBoxW(g_main_window,
                                    std::wstring(gui::reboot_failure_message())
                                        .c_str(),
                                    kSetupTitle, MB_OK | MB_ICONWARNING);
                    }
                    PostMessageW(g_main_window, kWmRebootDone, 0, 0);
                    DestroyWindow(hwnd);
                } else if (g_reboot_label != nullptr) {
                    const std::wstring label =
                        gui::reboot_countdown_message(g_reboot_seconds);
                    SetWindowTextW(g_reboot_label, label.c_str());
                }
                return 0;
            }
            break;
        case WM_COMMAND:
            if (LOWORD(wparam) == kIdCancelReboot) {
                g_reboot.cancel_countdown();
                if (g_reboot_timer != 0) KillTimer(hwnd, 1);
                g_reboot_timer = 0;
                PostMessageW(g_main_window, kWmRebootDone, 0, 0);
                DestroyWindow(hwnd);
                return 0;
            }
            break;
        case WM_DESTROY:
            g_reboot_window = nullptr;
            g_reboot_label = nullptr;
            return 0;
    }
    return DefWindowProcW(hwnd, message, wparam, lparam);
}

void open_reboot_countdown() {
    static bool registered = false;
    if (!registered) {
        WNDCLASSW wc{};
        wc.style = CS_HREDRAW | CS_VREDRAW;
        wc.lpfnWndProc = reboot_window_proc;
        wc.hInstance = g_instance;
        wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
        wc.lpszClassName = L"RosXingMaRebootCountdown";
        if (!RegisterClassW(&wc)) return;
        registered = true;
    }
    g_reboot_seconds = gui::kRebootCountdownSeconds;
    g_reboot_window = CreateWindowExW(
        0, L"RosXingMaRebootCountdown", L"即将重启",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU, CW_USEDEFAULT, CW_USEDEFAULT,
        380, 145, nullptr, nullptr, g_instance, nullptr);
    if (g_reboot_window == nullptr) return;
    ShowWindow(g_reboot_window, SW_SHOW);
    g_reboot_timer = SetTimer(g_reboot_window, 1, 1000, nullptr);
}

void set_status(const std::wstring& text) {
    if (g_status != nullptr) SetWindowTextW(g_status, text.c_str());
}

// During any operation all interactive controls are disabled, including the
// agreement and pack checkboxes and the license button. A second click cannot
// re-enter do_install/do_uninstall, and restoring derives enablement from the
// current agreement/availability instead of blindly re-enabling everything.
void apply_busy_ui(bool busy) {
    const BOOL interactive = busy ? FALSE : TRUE;
    if (g_agreement_check != nullptr) EnableWindow(g_agreement_check, interactive);
    if (g_attach_pack_check != nullptr) EnableWindow(g_attach_pack_check, interactive);
    if (g_delete_data_check != nullptr) EnableWindow(g_delete_data_check, interactive);
    if (g_view_license_button != nullptr) EnableWindow(g_view_license_button, interactive);
    if (g_install_button != nullptr) {
        EnableWindow(g_install_button,
                     !busy && g_agreement.install_enabled() &&
                             g_available.install
                         ? TRUE
                         : FALSE);
    }
    if (g_uninstall_button != nullptr) {
        EnableWindow(g_uninstall_button,
                     !busy && g_available.uninstall ? TRUE : FALSE);
    }
    if (g_status_button != nullptr) {
        EnableWindow(g_status_button,
                     !busy && g_available.status ? TRUE : FALSE);
    }
}

class BusyGuard {
public:
    BusyGuard() : started_(g_busy.begin()) {
        if (started_) apply_busy_ui(true);
    }
    ~BusyGuard() {
        if (started_) {
            g_busy.end();
            apply_busy_ui(false);
        }
    }
    bool started() const noexcept { return started_; }

    BusyGuard(const BusyGuard&) = delete;
    BusyGuard& operator=(const BusyGuard&) = delete;

private:
    bool started_;
};

std::wstring bytes_to_wide(const std::string& bytes) {
    if (bytes.empty()) return {};
    int needed = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS,
                                     bytes.data(),
                                     static_cast<int>(bytes.size()), nullptr, 0);
    UINT code_page = CP_UTF8;
    if (needed <= 0) {
        code_page = CP_ACP;
        needed = MultiByteToWideChar(code_page, 0, bytes.data(),
                                     static_cast<int>(bytes.size()), nullptr, 0);
    }
    if (needed <= 0) return L"(output decode failed)";
    std::wstring out(static_cast<std::size_t>(needed), L'\0');
    MultiByteToWideChar(code_page, 0, bytes.data(),
                        static_cast<int>(bytes.size()), out.data(), needed);
    return out;
}

std::wstring utf8_to_wide(const char* text) {
    return bytes_to_wide(std::string(text));
}

std::wstring limit(const std::wstring& text, std::size_t max_chars) {
    return text.size() <= max_chars ? text : text.substr(0, max_chars) + L"…";
}

bool path_join(const std::wstring& dir, const wchar_t* name,
               std::wstring& out) {
    if (dir.empty()) return false;
    out = dir;
    if (out.back() != L'\\') out.push_back(L'\\');
    out += name;
    return true;
}

bool write_bytes(const std::wstring& path, const unsigned char* data,
                 std::size_t size) {
    HANDLE handle = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr,
                                CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (handle == INVALID_HANDLE_VALUE) return false;
    std::size_t done = 0;
    while (done < size) {
        const DWORD chunk = static_cast<DWORD>(
            size - done > 0x10000000u ? 0x10000000u : size - done);
        DWORD written = 0;
        if (!WriteFile(handle, data + done, chunk, &written, nullptr) ||
            written == 0) {
            CloseHandle(handle);
            return false;
        }
        done += written;
    }
    CloseHandle(handle);
    return true;
}

bool read_bytes(const std::wstring& path, std::vector<unsigned char>& out) {
    HANDLE handle = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ,
                                nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL,
                                nullptr);
    if (handle == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER size{};
    if (!GetFileSizeEx(handle, &size) || size.QuadPart < 0 ||
        size.QuadPart > 0x7fffffffLL) {
        CloseHandle(handle);
        return false;
    }
    out.assign(static_cast<std::size_t>(size.QuadPart), 0);
    bool ok = true;
    if (!out.empty()) {
        DWORD read = 0;
        ok = ReadFile(handle, out.data(), static_cast<DWORD>(out.size()), &read,
                      nullptr) != FALSE &&
             read == out.size();
    }
    CloseHandle(handle);
    return ok;
}

bool load_resource_bytes(WORD id, std::vector<unsigned char>& out) {
    HRSRC resource =
        FindResourceW(g_instance, MAKEINTRESOURCEW(id),
                      MAKEINTRESOURCEW(10));  // RT_RCDATA, wide form
    if (resource == nullptr) return false;
    HGLOBAL global = LoadResource(g_instance, resource);
    if (global == nullptr) return false;
    const DWORD size = SizeofResource(g_instance, resource);
    const void* data = LockResource(global);
    if (size == 0 || data == nullptr) return false;
    const auto* bytes = static_cast<const unsigned char*>(data);
    out.assign(bytes, bytes + size);
    return true;
}

bool inflate_payload(WORD id, std::size_t compressed_size,
                     std::size_t uncompressed_size, std::uint32_t crc,
                     const wchar_t* file_name) {
    std::vector<unsigned char> compressed;
    if (!load_resource_bytes(id, compressed) ||
        compressed.size() != compressed_size) {
        return false;
    }
    std::vector<unsigned char> output(uncompressed_size);
    mz_ulong produced = static_cast<mz_ulong>(uncompressed_size);
    mz_ulong consumed = static_cast<mz_ulong>(compressed.size());
    if (mz_uncompress2(output.data(), &produced, compressed.data(), &consumed) !=
            MZ_OK ||
        produced != uncompressed_size) {
        return false;
    }
    if (mz_crc32(MZ_CRC32_INIT, output.data(), produced) != crc) return false;
    std::wstring path;
    return path_join(g_temp_dir, file_name, path) &&
           write_bytes(path, output.data(), output.size());
}

bool prepare_payloads() {
    wchar_t root[MAX_PATH + 1] = {};
    if (GetTempPathW(MAX_PATH, root) == 0) return false;
    wchar_t directory[MAX_PATH + 1] = {};
    if (GetTempFileNameW(root, L"xms", 0, directory) == 0) return false;
    (void)DeleteFileW(directory);
    if (!CreateDirectoryW(directory, nullptr) &&
        GetLastError() != ERROR_ALREADY_EXISTS) {
        return false;
    }
    g_temp_dir = directory;
    if (!inflate_payload(ROSXINGMA_IDR_IME_PAYLOAD,
                         payload::kImeCompressedSize,
                         payload::kImeUncompressedSize, payload::kImeCrc32,
                         kImeFileName) ||
        !inflate_payload(ROSXINGMA_IDR_CLI_PAYLOAD,
                         payload::kCliCompressedSize,
                         payload::kCliUncompressedSize, payload::kCliCrc32,
                         kCliFileName) ||
        !inflate_payload(ROSXINGMA_IDR_TABLECLI_PAYLOAD,
                         payload::kTableCliCompressedSize,
                         payload::kTableCliUncompressedSize,
                         payload::kTableCliCrc32, kTableCliFileName) ||
        !inflate_payload(ROSXINGMA_IDR_CONFIG_PAYLOAD,
                         payload::kConfigCompressedSize,
                         payload::kConfigUncompressedSize,
                         payload::kConfigCrc32, kConfigFileName)) {
        return false;
    }
    if (!path_join(g_temp_dir, kCliFileName, g_cli_path) ||
        !path_join(g_temp_dir, kTableCliFileName, g_table_cli_path) ||
        !path_join(g_temp_dir, kConfigFileName, g_config_path)) {
        return false;
    }
    return true;
}

struct CliResult {
    int code = -1;
    std::wstring output;
};

CliResult run_process(const std::wstring& executable,
                      const std::wstring& arguments,
                      bool report_install_steps = false) {
    CliResult result;
    if (executable.empty()) return result;
    std::wstring command = L"\"" + executable + L"\" " + arguments;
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
        CreateProcessW(executable.c_str(), mutable_command.data(), nullptr,
                       nullptr, TRUE, CREATE_NO_WINDOW, nullptr, nullptr,
                       &startup, &process);
    CloseHandle(write_handle);
    if (!started) {
        CloseHandle(read_handle);
        return result;
    }
    std::string bytes;
    std::size_t processed = 0;
    char buffer[1024];
    DWORD read = 0;
    while (ReadFile(read_handle, buffer, sizeof(buffer), &read, nullptr) &&
           read > 0) {
        bytes.append(buffer, read);
        // The CLI's Chinese labels are clipped in a pipe; render the wording
        // in the GUI from the ASCII [n/4] marker it does deliver.
        if (report_install_steps) {
            std::size_t start = processed;
            for (std::size_t i = start; i < bytes.size(); ++i) {
                if (bytes[i] != '\n') continue;
                const std::string line = bytes.substr(start, i - start);
                const std::wstring wide_line(line.begin(), line.end());
                const int step = gui::parse_install_step(wide_line);
                if (step > 0) set_status(gui::install_step_message(step));
                start = i + 1;
            }
            processed = start;
        }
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

CliResult run_cli(const std::wstring& arguments) {
    return run_process(g_cli_path, arguments);
}

void show_pack_failure(const std::wstring& stage, int code) {
    const std::wstring message =
        gui::pack_failure_message(stage, code) + L"\n\n下载页面：\n" +
        ROSXINGMA_PACK86_PAGE_URL +
        L"\n\n点击「确定」在浏览器中打开该页面。";
    if (MessageBoxW(g_main_window, message.c_str(), kSetupTitle,
                    MB_OKCANCEL | MB_ICONWARNING) == IDOK) {
        (void)ShellExecuteW(nullptr, L"open", ROSXINGMA_PACK86_PAGE_URL,
                            nullptr, nullptr, SW_SHOWNORMAL);
    }
}

// 0.0.17: source selection is "same-directory whitelisted zip first, remote
// otherwise". Hash comparison is the only discovery rule; file names are
// irrelevant. The CLI keeps the single authoritative pack validation path.
std::string narrow_ascii(const wchar_t* text) {
    std::string out;
    if (text == nullptr) return out;
    for (const wchar_t* p = text; *p != L'\0'; ++p) {
        out.push_back(static_cast<char>(*p & 0x7fu));  // digests are ASCII
    }
    return out;
}

bool module_directory(std::wstring& out) {
    wchar_t path[MAX_PATH + 1] = {};
    const DWORD used = GetModuleFileNameW(nullptr, path, MAX_PATH);
    if (used == 0 || used >= MAX_PATH) return false;
    const std::wstring full(path, used);
    const std::size_t slash = full.find_last_of(L"\\/");
    if (slash == std::wstring::npos) return false;
    out = full.substr(0, slash);
    return !out.empty();
}

bool find_local_packs(const std::wstring& dir,
                      const std::vector<std::string>& whitelist,
                      std::vector<gui::PackCandidate>& out) {
    std::wstring pattern;
    if (!path_join(dir, L"*.zip", pattern)) return false;
    WIN32_FIND_DATAW found{};
    const HANDLE handle = FindFirstFileW(pattern.c_str(), &found);
    if (handle == INVALID_HANDLE_VALUE) return false;
    do {
        if (found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        std::wstring path;
        if (!path_join(dir, found.cFileName, path)) continue;
        std::vector<unsigned char> bytes;
        if (!read_bytes(path, bytes) || bytes.empty()) continue;
        const std::string digest = roxingma::sha256_hex(std::string_view(
            reinterpret_cast<const char*>(bytes.data()), bytes.size()));
        if (gui::pack_hash_allowed(digest, whitelist)) {
            out.push_back({digest, path});
        }
    } while (FindNextFileW(handle, &found));
    (void)FindClose(handle);
    return true;
}

bool import_pack_zip(const std::wstring& zip_path) {
    const std::wstring arguments =
        L"pack install \"" + zip_path + L"\" --accept-third-party-license";
    const CliResult result = run_process(g_table_cli_path, arguments);
    if (result.code != 0) {
        show_pack_failure(L"导入", result.code);
        return false;
    }
    return true;
}

bool install_optional_pack() {
    set_status(std::wstring(gui::pack_progress_message(1)));

    std::wstring app_dir;
    std::vector<gui::PackCandidate> local;
    if (module_directory(app_dir)) {
        const auto whitelist = gui::parse_sha256_whitelist(
            narrow_ascii(ROSXINGMA_PACK86_SHA256_W));
        (void)find_local_packs(app_dir, whitelist, local);
    }
    const auto unique = gui::unique_pack_candidates(local);

    std::wstring zip_path;
    if (unique.empty()) {
        set_status(std::wstring(gui::pack_local_source_message(false, L"")));
        if (!path_join(g_temp_dir, L"shape86-pack.zip", zip_path)) {
            show_pack_failure(L"临时目录", 4);
            return false;
        }
        const HRESULT downloaded = URLDownloadToFileW(
            nullptr, ROSXINGMA_PACK86_ZIP_URL, zip_path.c_str(), 0, nullptr);
        if (FAILED(downloaded)) {
            show_pack_failure(L"下载", static_cast<int>(downloaded & 0xffff));
            return false;
        }
    } else if (unique.size() == 1) {
        const std::size_t slash = unique[0].file_name.find_last_of(L"\\/");
        const std::wstring name =
            slash == std::wstring::npos ? unique[0].file_name
                                        : unique[0].file_name.substr(slash + 1);
        set_status(gui::pack_local_source_message(true, name));
    } else {
        set_status(
            gui::pack_local_candidates_message(static_cast<int>(unique.size())));
    }

    set_status(std::wstring(gui::pack_progress_message(2)));
    set_status(std::wstring(gui::pack_progress_message(3)));
    if (unique.empty()) {
        if (!import_pack_zip(zip_path)) return false;
    } else {
        for (const gui::PackCandidate& pack : unique) {
            if (!import_pack_zip(pack.file_name)) return false;
        }
    }
    set_status(L"86 版码表已安装并设为当前表；请重启或重新登录。");
    return true;
}

LRESULT CALLBACK license_window_proc(HWND hwnd, UINT message, WPARAM wparam,
                                     LPARAM lparam) {
    switch (message) {
        case WM_CREATE: {
            const std::wstring text = utf8_to_wide(kLicenseText);
            CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", text.c_str(),
                            WS_CHILD | WS_VISIBLE | WS_VSCROLL | ES_MULTILINE |
                                ES_READONLY | ES_AUTOVSCROLL,
                            10, 10, 560, 360, hwnd,
                            reinterpret_cast<HMENU>(100), nullptr, nullptr);
            CreateWindowExW(0, L"BUTTON", L"关闭",
                            WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 240, 380,
                            100, 30, hwnd, reinterpret_cast<HMENU>(IDCANCEL),
                            nullptr, nullptr);
            return 0;
        }
        case WM_COMMAND:
            if (LOWORD(wparam) == IDCANCEL) {
                DestroyWindow(hwnd);
                return 0;
            }
            break;
        case WM_CLOSE:
            DestroyWindow(hwnd);
            return 0;
    }
    return DefWindowProcW(hwnd, message, wparam, lparam);
}

void open_license_window() {
    static bool registered = false;
    if (!registered) {
        WNDCLASSW window_class{};
        window_class.style = CS_HREDRAW | CS_VREDRAW;
        window_class.lpfnWndProc = license_window_proc;
        window_class.hInstance = g_instance;
        window_class.hbrBackground =
            reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
        window_class.lpszClassName = L"RosXingMaSetupLicense";
        if (!RegisterClassW(&window_class)) return;
        registered = true;
    }
    HWND hwnd = CreateWindowExW(
        0, L"RosXingMaSetupLicense", L"RosXingMa 许可协议",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
        CW_USEDEFAULT, CW_USEDEFAULT, 600, 450, nullptr, nullptr, g_instance,
        nullptr);
    if (hwnd != nullptr) ShowWindow(hwnd, SW_SHOW);
}

LRESULT CALLBACK pack_window_proc(HWND hwnd, UINT message, WPARAM wparam,
                                  LPARAM lparam) {
    switch (message) {
        case WM_CREATE: {
            const std::wstring text = utf8_to_wide(kPackNoticeText);
            CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", text.c_str(),
                            WS_CHILD | WS_VISIBLE | WS_VSCROLL | ES_MULTILINE |
                                ES_READONLY | ES_AUTOVSCROLL,
                            10, 10, 560, 360, hwnd,
                            reinterpret_cast<HMENU>(kIdPackText), nullptr,
                            nullptr);
            g_pack_agree = CreateWindowExW(
                0, L"BUTTON", L"我已阅读并同意上述第三方许可与权利提示",
                WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX | WS_TABSTOP, 10, 380,
                360, 22, hwnd, reinterpret_cast<HMENU>(kIdPackAgree), nullptr,
                nullptr);
            g_pack_accept = CreateWindowExW(
                0, L"BUTTON", L"同意并继续",
                WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON | WS_TABSTOP, 380, 378,
                120, 26, hwnd, reinterpret_cast<HMENU>(kIdPackAccept), nullptr,
                nullptr);
            EnableWindow(g_pack_accept, FALSE);
            CreateWindowExW(0, L"BUTTON", L"取消",
                            WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON | WS_TABSTOP,
                            510, 378, 70, 26, hwnd,
                            reinterpret_cast<HMENU>(kIdPackCancel), nullptr,
                            nullptr);
            return 0;
        }
        case WM_COMMAND:
            switch (LOWORD(wparam)) {
                case kIdPackAgree: {
                    const bool checked =
                        SendMessageW(reinterpret_cast<HWND>(lparam),
                                     BM_GETCHECK, 0, 0) == BST_CHECKED;
                    EnableWindow(g_pack_accept, checked ? TRUE : FALSE);
                    return 0;
                }
                case kIdPackAccept:
                    g_pack_consent.set_accepted(true);
                    g_pack_dialog_done = true;
                    DestroyWindow(hwnd);
                    return 0;
                case kIdPackCancel:
                    g_pack_dialog_done = true;
                    DestroyWindow(hwnd);
                    return 0;
            }
            return 0;
        case WM_CLOSE:
            g_pack_dialog_done = true;
            DestroyWindow(hwnd);
            return 0;
    }
    return DefWindowProcW(hwnd, message, wparam, lparam);
}

bool show_pack_consent() {
    // The consent dialog owns a nested message loop; keep the main window
    // locked for its whole lifetime so no action can be started behind it.
    BusyGuard guard;
    if (!guard.started()) return false;
    static bool registered = false;
    if (!registered) {
        WNDCLASSW window_class{};
        window_class.style = CS_HREDRAW | CS_VREDRAW;
        window_class.lpfnWndProc = pack_window_proc;
        window_class.hInstance = g_instance;
        window_class.hbrBackground =
            reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
        window_class.lpszClassName = L"RosXingMaSetupPackConsent";
        if (!RegisterClassW(&window_class)) return false;
        registered = true;
    }
    g_pack_consent.set_accepted(false);
    g_pack_dialog_done = false;
    HWND hwnd = CreateWindowExW(
        0, L"RosXingMaSetupPackConsent", L"86 版形码数据包 · 第三方许可",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU,
        CW_USEDEFAULT, CW_USEDEFAULT, 600, 470, nullptr, nullptr, g_instance,
        nullptr);
    if (hwnd == nullptr) return false;
    ShowWindow(hwnd, SW_SHOW);
    UpdateWindow(hwnd);
    MSG message{};
    while (!g_pack_dialog_done && GetMessageW(&message, nullptr, 0, 0)) {
        if (IsDialogMessageW(hwnd, &message)) continue;
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    return g_pack_consent.accepted();
}

void do_install() {
    if (!g_available.install || !g_agreement.install_enabled()) return;
    if (g_pack_consent.checked() && !g_pack_consent.accepted()) {
        set_status(L"请先阅读并同意 86 版数据包的第三方许可。");
        return;
    }
    BusyGuard guard;
    if (!guard.started()) return;
    // M6: the shared UI soft keyboard needs RoseSymbol. Install it before the
    // CLI steps; a font failure only blanks exotic key faces, it must never
    // abort the shape-code IME install.
    std::wstring font_detail;
    const bool font_ok = rospinyin::shared::rose::install(
        rospinyin::shared::rose::kXingmaInstallKey, &font_detail);
    set_status(gui::install_step_message(1));
    const CliResult result =
        run_process(g_cli_path, L"--install \"" + g_temp_dir + L"\"", true);
    const bool ok = result.code == 0;
    std::wstring message = gui::result_message(L"安装", ok, result.code);
    if (!font_ok) {
        message += L"\n\n警告：软键盘符号字体未安装成功，部分键面将显示空白。\n" +
                   font_detail;
    }
    const std::wstring detail = gui::visible_cli_output(result.output);
    if (!detail.empty()) message += L"\n\n" + limit(detail, 600);
    if (ok) {
        if (g_pack_consent.ready()) {
            if (install_optional_pack()) {
                message += L"\n86 版码表已安装并设为当前表。";
            } else {
                message += L"\n86 版码表未安装；主程序已安装，可稍后手动导入。";
            }
        } else {
            message += L"\n默认未附带码表，请用「码表管理」导入您合法持有的码表。";
        }
    }
    set_status(ok ? L"安装完成。" : L"安装失败。");
    if (ok && gui::should_close_after_install(true)) {
        const std::wstring prompt =
            message + L"\n\n" + std::wstring(gui::reboot_prompt_message());
        const int answer =
            MessageBoxW(g_main_window, prompt.c_str(), kSetupTitle,
                        MB_YESNO | MB_ICONINFORMATION | MB_DEFBUTTON2);
        const auto choice = gui::reboot_choice_from_answer(answer);
        g_reboot.run_choice(choice, [] {
            if (!try_reboot()) g_reboot.note_reboot_failed();
        });
        if (choice == gui::RebootChoice::Yes) {
            EnableWindow(g_main_window, FALSE);
            open_reboot_countdown();
        } else {
            PostMessageW(g_main_window, WM_CLOSE, 0, 0);
        }
        return;
    }
    MessageBoxW(g_main_window, message.c_str(), kSetupTitle,
                MB_OK | MB_ICONERROR);
}

void do_uninstall() {
    if (!g_available.uninstall) return;
    BusyGuard guard;
    if (!guard.started()) return;
    set_status(L"正在卸载…");
    const std::wstring arguments =
        g_delete_data ? L"--uninstall --delete-user-data" : L"--uninstall";
    const CliResult result = run_cli(arguments);
    const bool ok = result.code == 0;
    // DEF-011: the CLI's --uninstall now owns font cleanup. It samples the
    // ownership marker before deleting HKCU\SOFTWARE\RosXingMa, so a call here
    // (after that deletion) would misread the font as System and skip it.
    set_status(gui::result_message(L"卸载", ok, result.code));
    std::wstring message = gui::result_message(L"卸载", ok, result.code);
    const std::wstring detail = gui::visible_cli_output(result.output);
    if (!detail.empty()) message += L"\n\n" + limit(detail, 600);
    if (ok) {
        message += g_delete_data ? L"\n\n用户码表已删除。"
                                 : L"\n\n用户码表已保留。";
        message += L"请重启或重新登录后生效。";
    }
    MessageBoxW(g_main_window, message.c_str(), kSetupTitle,
                ok ? MB_OK | MB_ICONINFORMATION : MB_OK | MB_ICONERROR);
}

void do_status() {
    if (!g_available.status) return;
    BusyGuard guard;
    if (!guard.started()) return;
    set_status(L"正在读取状态…");
    const CliResult result = run_cli(L"--status");
    const std::wstring detail = gui::visible_cli_output(result.output);
    set_status(detail.empty()
                   ? gui::result_message(L"状态", result.code == 0, result.code)
                   : limit(detail, 600));
}

inline gui::WindowTexts make_texts() {
    return gui::make_window_texts(ROSXINGMA_SETUP_VERSION_STRING);
}

LRESULT CALLBACK window_proc(HWND hwnd, UINT message, WPARAM wparam,
                             LPARAM lparam) {
    switch (message) {
        case WM_CREATE: {
            g_main_window = hwnd;
            const auto texts = make_texts();
            CreateWindowExW(0, L"STATIC", texts.version_label.c_str(),
                            WS_CHILD | WS_VISIBLE | SS_LEFT, 20, 12, 430, 22,
                            hwnd, reinterpret_cast<HMENU>(kIdVersion), nullptr,
                            nullptr);
            g_install_button = CreateWindowExW(
                0, L"BUTTON", texts.install_label.c_str(),
                WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON | WS_TABSTOP, 20, 44,
                140, 36, hwnd, reinterpret_cast<HMENU>(kIdInstall), nullptr,
                nullptr);
            g_uninstall_button = CreateWindowExW(
                0, L"BUTTON", texts.uninstall_label.c_str(),
                WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON | WS_TABSTOP, 170, 44,
                140, 36, hwnd, reinterpret_cast<HMENU>(kIdUninstall), nullptr,
                nullptr);
            g_status_button = CreateWindowExW(
                0, L"BUTTON", texts.status_label.c_str(),
                WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON | WS_TABSTOP, 320, 44,
                140, 36, hwnd, reinterpret_cast<HMENU>(kIdStatus), nullptr,
                nullptr);

            UINT agreement_style = WS_CHILD | WS_VISIBLE | WS_TABSTOP;
            if (gui::agreement_control_spec().auto_toggle) {
                agreement_style |= BS_AUTOCHECKBOX;
            }
            g_agreement_check = CreateWindowExW(
                0, L"BUTTON", texts.agreement_label.c_str(), agreement_style,
                20, 92, 260, 22, hwnd,
                reinterpret_cast<HMENU>(kIdAgreement), nullptr, nullptr);
            g_view_license_button = CreateWindowExW(
                0, L"BUTTON", texts.view_license_label.c_str(),
                WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON | WS_TABSTOP, 290, 92,
                170, 24, hwnd, reinterpret_cast<HMENU>(kIdViewLicense), nullptr,
                nullptr);

            g_attach_pack_check = CreateWindowExW(
                0, L"BUTTON", L"附带安装 86 版形码数据包（需另行同意第三方许可）",
                WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX | WS_TABSTOP, 20, 122,
                440, 22, hwnd, reinterpret_cast<HMENU>(kIdAttachPack), nullptr,
                nullptr);
            const std::wstring hint(gui::table_hint_message());
            CreateWindowExW(0, L"STATIC", hint.c_str(),
                            WS_CHILD | WS_VISIBLE | SS_LEFT, 20, 150, 440, 66,
                            hwnd, reinterpret_cast<HMENU>(kIdTableHint),
                            nullptr, nullptr);
            g_delete_data_check = CreateWindowExW(
                0, L"BUTTON", texts.delete_data_label.c_str(),
                WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX | WS_TABSTOP, 20, 222,
                440, 22, hwnd, reinterpret_cast<HMENU>(kIdDeleteData), nullptr,
                nullptr);
            const std::wstring whatsnew = gui::format_whatsnew(
                utf8_to_wide(kWhatsNewText));
            CreateWindowExW(0, L"STATIC", whatsnew.c_str(),
                            WS_CHILD | WS_VISIBLE | SS_LEFT, 20, 252, 440, 70,
                            hwnd, reinterpret_cast<HMENU>(kIdWhatsNew), nullptr,
                            nullptr);
            g_status = CreateWindowExW(
                0, L"STATIC", L"", WS_CHILD | WS_VISIBLE | SS_LEFT, 20, 328,
                440, 76, hwnd, reinterpret_cast<HMENU>(kIdStatusText), nullptr,
                nullptr);
            CreateWindowExW(
                0, L"STATIC",
                L"单文件安装器：运行时解压到临时目录；安装后请重启或重新登录。",
                WS_CHILD | WS_VISIBLE | SS_LEFT, 20, 410, 440, 40, hwnd,
                reinterpret_cast<HMENU>(kIdFooter), nullptr, nullptr);

            apply_busy_ui(false);
            set_status(L"已就绪。请先勾选同意许可协议后再安装。");
            return 0;
        }
        case WM_COMMAND:
            if (g_busy.busy()) return 0;
            switch (LOWORD(wparam)) {
                case kIdAgreement: {
                    const bool checked =
                        SendMessageW(reinterpret_cast<HWND>(lparam),
                                     BM_GETCHECK, 0, 0) == BST_CHECKED;
                    g_agreement.set_checked(checked);
                    EnableWindow(g_install_button, checked ? TRUE : FALSE);
                    set_status(checked ? L"已同意协议，可以安装。"
                                       : L"请先勾选同意许可协议。");
                    return 0;
                }
                case kIdAttachPack: {
                    const bool checked =
                        SendMessageW(reinterpret_cast<HWND>(lparam),
                                     BM_GETCHECK, 0, 0) == BST_CHECKED;
                    g_pack_consent.set_checked(checked);
                    if (checked && !show_pack_consent()) {
                        g_pack_consent.set_checked(false);
                        SendMessageW(reinterpret_cast<HWND>(lparam),
                                     BM_SETCHECK, BST_UNCHECKED, 0);
                        set_status(L"未同意第三方许可，已取消附带码表。");
                    } else if (checked) {
                        set_status(L"已同意第三方许可，安装时将获取 86 码表。");
                    } else {
                        set_status(L"已取消附带码表。");
                    }
                    return 0;
                }
                case kIdDeleteData:
                    g_delete_data =
                        SendMessageW(reinterpret_cast<HWND>(lparam),
                                     BM_GETCHECK, 0, 0) == BST_CHECKED;
                    return 0;
                case kIdViewLicense:
                    open_license_window();
                    return 0;
                case kIdInstall:
                    do_install();
                    return 0;
                case kIdUninstall:
                    do_uninstall();
                    return 0;
                case kIdStatus:
                    do_status();
                    return 0;
            }
            return 0;
        case kWmRebootDone:
            EnableWindow(hwnd, TRUE);
            PostMessageW(hwnd, WM_CLOSE, 0, 0);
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
    if (!prepare_payloads()) {
        MessageBoxW(nullptr, L"内置组件解压失败，安装器无法启动。",
                    kSetupTitle, MB_OK | MB_ICONERROR);
        return 1;
    }
    WNDCLASSW window_class{};
    window_class.style = CS_HREDRAW | CS_VREDRAW;
    window_class.lpfnWndProc = window_proc;
    window_class.hInstance = instance;
    window_class.hbrBackground =
        reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
    window_class.lpszClassName = L"RosXingMaSetupGUI";
    if (!RegisterClassW(&window_class)) return 1;

    const auto texts = make_texts();
    HWND hwnd = CreateWindowExW(
        0, window_class.lpszClassName, texts.title.c_str(),
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
        CW_USEDEFAULT, CW_USEDEFAULT, 480, 490, nullptr, nullptr, instance,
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
