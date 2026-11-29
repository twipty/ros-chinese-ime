// RosXingMa - shape-code IME for ReactOS
// SPDX-License-Identifier: MIT
//
// Windows-free installer vocabulary: step order, error codes, user-facing
// messages and registry/path constants. The Win32 adapter in install.cpp
// performs the calls; host tests pin the sequence and wording.

#pragma once

#include <array>
#include <cstddef>
#include <string_view>

namespace roxingma {
namespace installer {

enum class InstallStep : int {
    CopyPayload = 1,    // .ime -> system32; tools/docs -> program folder
    RegisterLayout = 2, // ImmInstallIMEW -> dynamic HKL
    WriteRegistry = 3,  // HKLM\SOFTWARE\RosXingMa\Install
    CreateStartMenu = 4,
};

inline constexpr std::array<InstallStep, 4> kInstallSteps = {
    InstallStep::CopyPayload,
    InstallStep::RegisterLayout,
    InstallStep::WriteRegistry,
    InstallStep::CreateStartMenu,
};

enum class InstallErrorCode : int {
    Ok = 0,
    Usage = 1,
    IoError = 2,
    RegError = 3,
    VerifyFailed = 4,
    PlatformUnsupported = 5,
};

inline constexpr std::wstring_view kInstallKey =
    L"SOFTWARE\\RosXingMa\\Install";
inline constexpr std::wstring_view kSettingsKey =
    L"SOFTWARE\\RosXingMa\\Settings";
inline constexpr std::wstring_view kTablesKey =
    L"SOFTWARE\\RosXingMa\\Tables";
inline constexpr std::wstring_view kLayoutsKey =
    L"SYSTEM\\CurrentControlSet\\Control\\Keyboard Layouts";
inline constexpr std::wstring_view kImeFileName = L"rosxingma.ime";
inline constexpr std::wstring_view kProductDirName = L"RosXingMa";
inline constexpr std::wstring_view kConfigExeName = L"rosxingma-config.exe";
inline constexpr std::wstring_view kTableExeName = L"rosxingma-table.exe";
inline constexpr std::wstring_view kLayoutText =
    L"中文(简体) - RosXingMa";

inline std::wstring_view step_name(InstallStep step) {
    switch (step) {
        case InstallStep::CopyPayload:
            return L"[1/4] 拷贝 rosxingma.ime 到 system32";
        case InstallStep::RegisterLayout:
            return L"[2/4] 注册输入法布局 (ImmInstallIMEW)";
        case InstallStep::WriteRegistry:
            return L"[3/4] 写入 HKLM 安装信息";
        case InstallStep::CreateStartMenu:
            return L"[4/4] 创建开始菜单入口";
    }
    return L"";
}

inline std::wstring_view error_message(InstallErrorCode code) {
    switch (code) {
        case InstallErrorCode::Ok:
            return L"安装完成。请重启后用 Alt+Shift 切换到「中文(简体) - RosXingMa」。";
        case InstallErrorCode::Usage:
            return L"参数错误。使用 --install <目录> / --uninstall / --status。";
        case InstallErrorCode::IoError:
            return L"文件读写失败，请确认源文件存在且以管理员权限运行。";
        case InstallErrorCode::RegError:
            return L"注册表或输入法布局注册失败，请以管理员权限重试。";
        case InstallErrorCode::VerifyFailed:
            return L"源文件校验失败，安装未生效。";
        case InstallErrorCode::PlatformUnsupported:
            return L"当前平台未列入已验证范围，安装已取消。";
    }
    return L"未知错误。";
}

}  // namespace installer
}  // namespace roxingma
