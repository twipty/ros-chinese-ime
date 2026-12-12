// RosXingMa - shape-code IME for ReactOS
// SPDX-License-Identifier: MIT
//
// Standalone CLI installer. The Windows-free step vocabulary lives in
// installer_steps.hpp; this file only performs the OS calls. No Preload
// write, no hardcoded HKL, no code table shipped in the main package.

#include <roxingma/installer_steps.hpp>

// DEF-011: shared RoseSymbol cleanup, metadata only (no glyph blob).
#include "rose_symbol_cleanup.hpp"

#include <windows.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <imm.h>

#include <cstdint>
#include <cstdio>
#include <cwchar>
#include <string>

namespace {

using roxingma::installer::InstallErrorCode;
using roxingma::installer::InstallStep;
using roxingma::installer::kConfigExeName;
using roxingma::installer::kImeFileName;
using roxingma::installer::kInstallKey;
using roxingma::installer::kInstallSteps;
using roxingma::installer::kLayoutsKey;
using roxingma::installer::kLayoutText;
using roxingma::installer::kProductDirName;
using roxingma::installer::kSettingsKey;
using roxingma::installer::kTableExeName;
using roxingma::installer::kTablesKey;

void say(std::wstring_view text) {
    std::wprintf(L"%.*ls\n", static_cast<int>(text.size()), text.data());
}

std::wstring str(std::wstring_view text) {
    return std::wstring(text.begin(), text.end());
}

bool file_exists(const std::wstring& path) {
    return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES;
}

std::wstring system_directory() {
    wchar_t buffer[MAX_PATH + 1] = {};
    const UINT length = GetSystemDirectoryW(buffer, MAX_PATH);
    return length == 0 ? std::wstring() : std::wstring(buffer, length);
}

std::wstring special_folder(int csidl) {
    wchar_t path[MAX_PATH + 1] = {};
    if (FAILED(SHGetFolderPathW(nullptr, csidl, nullptr, 0, path))) return {};
    return std::wstring(path);
}

bool copy_one(const std::wstring& from, const std::wstring& to) {
    return CopyFileW(from.c_str(), to.c_str(), FALSE) != FALSE;
}

bool reg_write_sz(HKEY root, const std::wstring& key, const wchar_t* name,
                  const std::wstring& value) {
    HKEY handle = nullptr;
    if (RegCreateKeyExW(root, key.c_str(), 0, nullptr, 0, KEY_SET_VALUE,
                        nullptr, &handle, nullptr) != ERROR_SUCCESS) {
        return false;
    }
    const DWORD bytes = static_cast<DWORD>((value.size() + 1) * sizeof(wchar_t));
    const LSTATUS status = RegSetValueExW(
        handle, name, 0, REG_SZ,
        reinterpret_cast<const BYTE*>(value.c_str()), bytes);
    RegCloseKey(handle);
    return status == ERROR_SUCCESS;
}

bool reg_write_dword(HKEY root, const std::wstring& key, const wchar_t* name,
                     std::uint32_t value) {
    HKEY handle = nullptr;
    if (RegCreateKeyExW(root, key.c_str(), 0, nullptr, 0, KEY_SET_VALUE,
                        nullptr, &handle, nullptr) != ERROR_SUCCESS) {
        return false;
    }
    const DWORD data = static_cast<DWORD>(value);
    const LSTATUS status = RegSetValueExW(
        handle, name, 0, REG_DWORD,
        reinterpret_cast<const BYTE*>(&data), sizeof(data));
    RegCloseKey(handle);
    return status == ERROR_SUCCESS;
}

bool reg_read_sz(HKEY root, const std::wstring& key, const wchar_t* name,
                 std::wstring& out) {
    HKEY handle = nullptr;
    if (RegOpenKeyExW(root, key.c_str(), 0, KEY_QUERY_VALUE, &handle) !=
        ERROR_SUCCESS) {
        return false;
    }
    DWORD size = 0;
    LSTATUS status = RegQueryValueExW(handle, name, nullptr, nullptr, nullptr,
                                      &size);
    if (status != ERROR_SUCCESS || size < sizeof(wchar_t) ||
        size > 64 * 1024) {
        RegCloseKey(handle);
        return false;
    }
    std::wstring value(size / sizeof(wchar_t), L'\0');
    status = RegQueryValueExW(handle, name, nullptr, nullptr,
                              reinterpret_cast<BYTE*>(&value[0]), &size);
    RegCloseKey(handle);
    if (status != ERROR_SUCCESS) return false;
    value.resize(wcsnlen(value.c_str(), value.size()));
    out = value;
    return true;
}

bool reg_read_dword(HKEY root, const std::wstring& key, const wchar_t* name,
                    std::uint32_t& out) {
    HKEY handle = nullptr;
    if (RegOpenKeyExW(root, key.c_str(), 0, KEY_QUERY_VALUE, &handle) !=
        ERROR_SUCCESS) {
        return false;
    }
    DWORD value = 0;
    DWORD type = 0;
    DWORD size = sizeof(value);
    const LSTATUS status = RegQueryValueExW(
        handle, name, nullptr, &type,
        reinterpret_cast<BYTE*>(&value), &size);
    RegCloseKey(handle);
    if (status != ERROR_SUCCESS || type != REG_DWORD) return false;
    out = static_cast<std::uint32_t>(value);
    return true;
}

bool reg_delete_tree(HKEY root, const std::wstring& key) {
    HKEY handle = nullptr;
    if (RegOpenKeyExW(root, key.c_str(), 0, KEY_ENUMERATE_SUB_KEYS, &handle) !=
        ERROR_SUCCESS) {
        return true;  // already absent
    }
    for (;;) {
        wchar_t name[256] = {};
        DWORD length = 255;
        const LSTATUS status = RegEnumKeyExW(handle, 0, name, &length, nullptr,
                                             nullptr, nullptr, nullptr);
        if (status != ERROR_SUCCESS) break;
        RegCloseKey(handle);
        reg_delete_tree(root, key + L"\\" + name);
        handle = nullptr;
        if (RegOpenKeyExW(root, key.c_str(), 0, KEY_ENUMERATE_SUB_KEYS,
                          &handle) != ERROR_SUCCESS) {
            break;
        }
    }
    if (handle != nullptr) RegCloseKey(handle);
    const LSTATUS status = RegDeleteKeyW(root, key.c_str());
    return status == ERROR_SUCCESS || status == ERROR_FILE_NOT_FOUND;
}

bool delete_tree(const std::wstring& path) {
    if (!file_exists(path)) return true;
    std::wstring double_ended = path;
    double_ended.push_back(L'\0');
    SHFILEOPSTRUCTW operation = {};
    operation.wFunc = FO_DELETE;
    operation.pFrom = double_ended.c_str();
    operation.fFlags = FOF_NOCONFIRMATION | FOF_SILENT | FOF_NOERRORUI;
    return SHFileOperationW(&operation) == 0;
}

bool create_shortcut(const std::wstring& link_path,
                     const std::wstring& target, const wchar_t* arguments,
                     const wchar_t* description) {
    IShellLinkW* link = nullptr;
    if (FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER,
                                IID_IShellLinkW,
                                reinterpret_cast<void**>(&link)))) {
        return false;
    }
    link->SetPath(target.c_str());
    link->SetArguments(arguments);
    link->SetDescription(description);
    IPersistFile* persist = nullptr;
    const bool ok = SUCCEEDED(link->QueryInterface(
                          IID_IPersistFile, reinterpret_cast<void**>(&persist))) &&
                    SUCCEEDED(persist->Save(link_path.c_str(), TRUE));
    if (persist != nullptr) persist->Release();
    link->Release();
    return ok;
}

std::wstring hkl_key(std::uint32_t hkl) {
    wchar_t buffer[16] = {};
    swprintf(buffer, 16, L"%08X", hkl);
    return str(kLayoutsKey) + L"\\" + buffer;
}

// ---- install ------------------------------------------------------------

InstallErrorCode install(const std::wstring& source_dir) {
    const std::wstring src_ime = source_dir + L"\\" + str(kImeFileName);
    if (!file_exists(src_ime)) return InstallErrorCode::VerifyFailed;

    const std::wstring system_dir = system_directory();
    const std::wstring program_files = special_folder(CSIDL_PROGRAM_FILES);
    if (system_dir.empty() || program_files.empty()) {
        return InstallErrorCode::PlatformUnsupported;
    }
    const std::wstring install_dir =
        program_files + L"\\" + str(kProductDirName);
    const std::wstring dst_ime = system_dir + L"\\" + str(kImeFileName);
    const std::wstring config_exe =
        install_dir + L"\\" + str(kConfigExeName);
    const std::wstring table_exe =
        install_dir + L"\\" + str(kTableExeName);
    std::uint32_t hkl = 0;

    for (const InstallStep step : kInstallSteps) {
        say(roxingma::installer::step_name(step));
        switch (step) {
            case InstallStep::CopyPayload:
                if (!copy_one(src_ime, dst_ime)) {
                    return InstallErrorCode::IoError;
                }
                CreateDirectoryW(install_dir.c_str(), nullptr);
                // Tools arrive with P4; copying them here keeps one installer
                // usable for both stages.
                for (const auto name : {kConfigExeName, kTableExeName}) {
                    const std::wstring candidate =
                        source_dir + L"\\" + str(name);
                    if (file_exists(candidate)) {
                        (void)copy_one(candidate,
                                       install_dir + L"\\" + str(name));
                    }
                }
                break;
            case InstallStep::RegisterLayout: {
                const HKL registered = ImmInstallIMEW(
                    dst_ime.c_str(), str(kLayoutText).c_str());
                if (registered == nullptr) return InstallErrorCode::RegError;
                hkl = static_cast<std::uint32_t>(
                    reinterpret_cast<std::uintptr_t>(registered));
                break;
            }
            case InstallStep::WriteRegistry: {
                const std::wstring key(kInstallKey);
                if (!reg_write_sz(HKEY_LOCAL_MACHINE, key, L"InstallDir",
                                  install_dir) ||
                    !reg_write_sz(HKEY_LOCAL_MACHINE, key, L"ConfigExe",
                                  config_exe) ||
                    !reg_write_sz(HKEY_LOCAL_MACHINE, key, L"TableExe",
                                  table_exe) ||
                    !reg_write_dword(HKEY_LOCAL_MACHINE, key, L"HKL", hkl)) {
                    return InstallErrorCode::RegError;
                }
                break;
            }
            case InstallStep::CreateStartMenu: {
                const std::wstring group =
                    special_folder(CSIDL_COMMON_PROGRAMS) + L"\\" +
                    str(kProductDirName);
                CreateDirectoryW(group.c_str(), nullptr);
                if (!create_shortcut(group + L"\\码表管理.lnk", config_exe,
                                     L"", L"码表管理") ||
                    !create_shortcut(group + L"\\命令行帮助.lnk", table_exe,
                                     L"--help", L"命令行帮助")) {
                    return InstallErrorCode::IoError;
                }
                break;
            }
        }
    }
    say(roxingma::installer::error_message(InstallErrorCode::Ok));
    return InstallErrorCode::Ok;
}

// ---- uninstall ----------------------------------------------------------

InstallErrorCode uninstall(bool delete_user_data) {
    // DEF-011: the RoseSymbol ownership marker lives in HKCU\SOFTWARE\RosXingMa,
    // which reg_delete_tree() wipes below. Sample it first, or the font is
    // forever classified as a pre-existing System face and never removed.
    const bool rose_font_owned = rospinyin::shared::rose::owned(
        rospinyin::shared::rose::kXingmaInstallKey);
    const std::wstring key(kInstallKey);
    std::wstring install_dir;
    std::uint32_t hkl = 0;
    (void)reg_read_sz(HKEY_LOCAL_MACHINE, key, L"InstallDir", install_dir);
    (void)reg_read_dword(HKEY_LOCAL_MACHINE, key, L"HKL", hkl);

    const std::wstring dst_ime =
        system_directory() + L"\\" + str(kImeFileName);
    if (file_exists(dst_ime) && DeleteFileW(dst_ime.c_str()) == FALSE) {
        return InstallErrorCode::IoError;
    }
    if (!install_dir.empty() && !delete_tree(install_dir)) {
        return InstallErrorCode::IoError;
    }
    const std::wstring group =
        special_folder(CSIDL_COMMON_PROGRAMS) + L"\\" +
        str(kProductDirName);
    (void)delete_tree(group);

    if (hkl != 0 && !reg_delete_tree(HKEY_LOCAL_MACHINE, hkl_key(hkl))) {
        return InstallErrorCode::RegError;
    }
    if (!reg_delete_tree(HKEY_LOCAL_MACHINE, L"SOFTWARE\\RosXingMa") ||
        !reg_delete_tree(HKEY_CURRENT_USER, L"SOFTWARE\\RosXingMa")) {
        return InstallErrorCode::RegError;
    }
    if (delete_user_data) {
        const std::wstring appdata = special_folder(CSIDL_APPDATA);
        if (!appdata.empty()) {
            (void)delete_tree(appdata + L"\\" + str(kProductDirName));
        }
    }
    // DEF-011: remove only a RoseSymbol we installed; a pre-existing font is
    // left alone. A file still mapped by GDI is queued for deletion at reboot
    // instead of being silently orphaned.
    std::wstring rose_detail;
    const auto rose_outcome = rospinyin::shared::rose::uninstall(
        rose_font_owned, rospinyin::shared::rose::kXingmaInstallKey,
        &rose_detail);
    switch (rose_outcome) {
        case imfw::rose_symbol::CleanupOutcome::Cleaned:
            if (rose_font_owned) {
                std::wprintf(L"RoseSymbol 字体：已移除\n");
            } else {
                std::wprintf(L"RoseSymbol 字体：保留（非本安装包安装）\n");
            }
            break;
        case imfw::rose_symbol::CleanupOutcome::DeferredToReboot:
            std::wprintf(L"RoseSymbol 字体：当前被占用，重启后自动移除\n");
            break;
        case imfw::rose_symbol::CleanupOutcome::Failed:
            std::fwprintf(stderr, L"RoseSymbol 字体清理失败：%ls\n",
                          rose_detail.empty() ? L"未知错误"
                                              : rose_detail.c_str());
            break;
    }
    std::wprintf(L"卸载完成；用户数据%s。\n",
                 delete_user_data ? L"已删除" : L"已保留");
    return InstallErrorCode::Ok;
}

void print_status() {
    const std::wstring key(kInstallKey);
    std::wstring install_dir;
    std::wstring config_exe;
    std::uint32_t hkl = 0;
    const bool installed = reg_read_sz(HKEY_LOCAL_MACHINE, key, L"InstallDir",
                                       install_dir);
    (void)reg_read_sz(HKEY_LOCAL_MACHINE, key, L"ConfigExe", config_exe);
    (void)reg_read_dword(HKEY_LOCAL_MACHINE, key, L"HKL", hkl);
    std::wprintf(L"安装状态  : %ls\n", installed ? L"已安装" : L"未安装");
    std::wprintf(L"安装目录  : %ls\n", install_dir.c_str());
    std::wprintf(L"配置工具  : %ls (%ls)\n", config_exe.c_str(),
                 file_exists(config_exe) ? L"存在" : L"未交付");
    std::wprintf(L"HKL       : %08X\n", hkl);
    const std::wstring dst_ime =
        system_directory() + L"\\" + str(kImeFileName);
    std::wprintf(L"system32  : %ls\n",
                 file_exists(dst_ime) ? L"存在" : L"缺失");
}

}  // namespace

int wmain(int argc, wchar_t** argv) {
    CoInitialize(nullptr);
    InstallErrorCode result = InstallErrorCode::Usage;
    if (argc >= 3 && wcscmp(argv[1], L"--install") == 0) {
        result = install(argv[2]);
    } else if (argc >= 2 && wcscmp(argv[1], L"--uninstall") == 0) {
        bool delete_user_data = false;
        for (int i = 2; i < argc; ++i) {
            if (wcscmp(argv[i], L"--delete-user-data") == 0) {
                delete_user_data = true;
            }
        }
        result = uninstall(delete_user_data);
    } else if (argc == 2 && wcscmp(argv[1], L"--status") == 0) {
        print_status();
        result = InstallErrorCode::Ok;
    } else {
        say(roxingma::installer::error_message(InstallErrorCode::Usage));
    }
    CoUninitialize();
    return static_cast<int>(result);
}
