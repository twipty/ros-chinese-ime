// RosXingMa - shape-code IME for ReactOS
// SPDX-License-Identifier: MIT
//
// Host tests for the Windows-free installer vocabulary. The Win32 adapter
// performs the calls; these checks pin the sequence, exit codes and wording.

#include <roxingma/installer_steps.hpp>

#include <array>
#include <iostream>
#include <string>

using namespace roxingma::installer;

namespace {

int failures = 0;

void check(bool condition, const char* what) {
    if (!condition) {
        std::cerr << "FAIL: " << what << "\n";
        ++failures;
    }
}

std::wstring as_string(std::wstring_view view) {
    return std::wstring(view.begin(), view.end());
}

void test_step_order() {
    check(kInstallSteps.size() == 4, "four install steps");
    check(kInstallSteps[0] == InstallStep::CopyPayload, "copy payload first");
    check(kInstallSteps[1] == InstallStep::RegisterLayout,
          "register layout second");
    check(kInstallSteps[2] == InstallStep::WriteRegistry,
          "registry after registration");
    check(kInstallSteps[3] == InstallStep::CreateStartMenu,
          "start menu last");
    for (const InstallStep step : kInstallSteps) {
        const std::wstring name = as_string(step_name(step));
        check(!name.empty(), "every step has a label");
        check(name.find(L"[") == 0, "step label carries its progress marker");
    }
}

void test_error_vocabulary() {
    const std::array<InstallErrorCode, 6> codes = {
        InstallErrorCode::Ok,
        InstallErrorCode::Usage,
        InstallErrorCode::IoError,
        InstallErrorCode::RegError,
        InstallErrorCode::VerifyFailed,
        InstallErrorCode::PlatformUnsupported,
    };
    for (const InstallErrorCode code : codes) {
        check(!as_string(error_message(code)).empty(),
              "every error code has a message");
    }
    check(static_cast<int>(InstallErrorCode::Ok) == 0, "success exit code 0");
    check(static_cast<int>(InstallErrorCode::Usage) == 1, "usage exit code 1");
    check(static_cast<int>(InstallErrorCode::IoError) == 2, "io exit code 2");
    check(static_cast<int>(InstallErrorCode::RegError) == 3, "reg exit code 3");
    check(static_cast<int>(InstallErrorCode::VerifyFailed) == 4,
          "verify exit code 4");
    check(static_cast<int>(InstallErrorCode::PlatformUnsupported) == 5,
          "platform exit code 5");
}

void test_constants() {
    check(as_string(kImeFileName) == L"rosxingma.ime", "IME file name");
    check(as_string(kProductDirName) == L"RosXingMa", "product directory");
    check(as_string(kConfigExeName) == L"rosxingma-config.exe",
          "config tool name");
    check(as_string(kTableExeName) == L"rosxingma-table.exe", "CLI name");
    check(as_string(kInstallKey) == L"SOFTWARE\\RosXingMa\\Install",
          "HKLM install key matches the plan");
    check(as_string(kSettingsKey) == L"SOFTWARE\\RosXingMa\\Settings",
          "HKCU settings key matches the plan");
    check(as_string(kTablesKey) == L"SOFTWARE\\RosXingMa\\Tables",
          "tables key matches the plan");
    check(as_string(kLayoutText).find(L"RosXingMa") != std::wstring::npos,
          "layout text names the product");
}

}  // namespace

int main() {
    test_step_order();
    test_error_vocabulary();
    test_constants();
    if (failures != 0) {
        std::cerr << failures << " check(s) failed\n";
        return 1;
    }
    std::cout << "installer_steps_test: all checks passed\n";
    return 0;
}
