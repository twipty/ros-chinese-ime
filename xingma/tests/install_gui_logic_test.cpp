// RosXingMa - shape-code IME for ReactOS
// SPDX-License-Identifier: MIT

#include <roxingma/install_gui_logic.hpp>

#include <cstdio>
#include <string>

namespace {

int failures = 0;

void check(bool condition, const char* what) {
    if (!condition) {
        std::fprintf(stderr, "FAIL: %s\n", what);
        ++failures;
    }
}

bool contains(std::wstring_view haystack, std::wstring_view needle) {
    return haystack.find(needle) != std::wstring_view::npos;
}

}  // namespace

int main() {
    using namespace roxingma::installer::gui;

    const auto texts = make_window_texts(L"0.0.13");
    check(contains(texts.title, L"0.0.13"), "title carries version");
    check(contains(texts.version_label, L"0.0.13"), "label carries version");
    const auto narrow = make_window_texts("0.0.13");
    check(narrow.title == texts.title, "narrow version yields same title");
    check(contains(texts.install_label, L"安装"), "install label");
    check(contains(texts.delete_data_label, L"默认不勾"),
          "delete-data is opt-in");

    AgreementState agreement;
    check(!agreement.install_enabled(), "install gated by default");
    agreement.set_checked(true);
    check(agreement.install_enabled(), "agreement opens install");
    agreement.set_checked(false);
    check(!agreement.install_enabled(), "agreement can be revoked");

    const auto control = agreement_control_spec();
    check(control.auto_toggle && control.keyboard_focusable,
          "agreement checkbox toggles itself and is tab-reachable");

    const std::wstring hint(table_hint_message());
    check(contains(hint, L"默认不附带码表"), "hint states default no table");
    check(contains(hint, L"不会后台静默下载"), "hint forbids silent download");
    check(!contains(hint, L"http"), "hint carries no URL");
    check(!contains(hint, L"一键"), "hint offers no one-click acquisition");
    check(!kDeleteUserDataByDefault, "user data preserved on uninstall");

    check(parse_install_step(L"[1/4] copy") == 1 &&
              parse_install_step(L"  [4/4] menu") == 4,
          "CLI step marker parsed");
    check(parse_install_step(L"[2/4]") == 2, "bare step marker parsed");
    check(parse_install_step(L"[0/4] bad") == 0 &&
              parse_install_step(L"[5/4] bad") == 0 &&
              parse_install_step(L"plain text") == 0,
          "invalid step markers rejected");
    for (int step = 1; step <= kInstallStepCount; ++step) {
        const std::wstring message = install_step_message(step);
        check(contains(message, std::to_wstring(step) + L"/4"),
              "step message carries its number");
        check(message.size() > 12, "step message carries wording");
    }
    check(contains(std::wstring(pack_progress_message(2)), L"解压"),
          "pack progress carries wording");

    BusyState busy;
    check(!busy.busy() && busy.begin() && busy.busy(), "busy starts");
    check(!busy.begin(), "reentrant operation rejected");
    busy.end();
    check(!busy.busy() && busy.begin(), "busy can restart after end");
    busy.end();

    PackConsentState consent;
    check(!consent.checked() && !consent.accepted() && !consent.ready(),
          "pack is opt-in and consent is separate");
    consent.set_checked(true);
    check(!consent.ready(), "check alone cannot start download");
    consent.set_accepted(true);
    check(consent.ready(), "check plus consent allows download");
    consent.set_accepted(false);
    check(!consent.ready(), "consent can be revoked");

    check(pack_entry_allowed("RosXingMa-Pack-Shape86-v1.0.0/pack.ini"),
          "archive directory prefix accepted");
    check(pack_entry_allowed("table.csv") && pack_entry_allowed("LICENSE"),
          "known pack files accepted");
    check(!pack_entry_allowed("../evil.exe") &&
              !pack_entry_allowed("C:/tmp/pack.ini.bak"),
          "unknown and traversal entries rejected");
    check(contains(pack_failure_message(L"下载", 2), L"错误码 2"),
          "failure message carries stage and code");

    const auto both = evaluate_availability(true, true);
    check(both.install && both.uninstall && both.status,
          "payload + cli enables all actions");
    const auto no_ime = evaluate_availability(false, true);
    check(!no_ime.install && no_ime.uninstall && no_ime.status,
          "missing payload disables install only");
    const auto no_cli = evaluate_availability(true, false);
    check(!no_cli.install && !no_cli.uninstall && !no_cli.status,
          "missing cli disables all actions");
    check(contains(readiness_message(no_cli), L"install-rosxingma.exe"),
          "readiness names the missing cli");
    check(contains(readiness_message(both), L"勾选"),
          "readiness repeats the agreement gate");

    const std::wstring ok = result_message(L"安装", true, 0);
    const std::wstring bad = result_message(L"卸载", false, 3);
    check(contains(ok, L"完成") && contains(ok, L"0"), "success result");
    check(contains(bad, L"失败") && contains(bad, L"3"), "failure result");

    check(reboot_choice_from_answer(6) == RebootChoice::Yes &&
              reboot_choice_from_answer(7) == RebootChoice::No &&
              reboot_choice_from_answer(0) == RebootChoice::No,
          "message-box answer maps to reboot choice");
    check(contains(std::wstring(reboot_prompt_message()), L"重启") &&
              contains(std::wstring(reboot_prompt_message()), L"否"),
          "reboot prompt asks and explains No");
    check(contains(reboot_countdown_message(kRebootCountdownSeconds), L"10") &&
              contains(reboot_countdown_message(kRebootCountdownSeconds), L"秒"),
          "countdown label carries seconds");
    check(contains(std::wstring(reboot_failure_message()), L"shutdown /r"),
          "reboot failure gives manual command");
    check(should_close_after_install(true) &&
              !should_close_after_install(false),
          "only completed install closes the installer");

    int reboot_calls = 0;
    RebootController reboot;
    reboot.run_choice(RebootChoice::No, [&] { ++reboot_calls; });
    reboot.countdown_elapsed();
    check(reboot_calls == 0 && !reboot.armed(), "No never arms reboot");
    reboot.run_choice(RebootChoice::Yes, [&] { ++reboot_calls; });
    reboot.countdown_elapsed();
    reboot.countdown_elapsed();
    check(reboot_calls == 1, "countdown fires reboot exactly once");
    reboot.note_reboot_failed();
    check(reboot.reboot_failed(), "reboot failure recorded");
    reboot.run_choice(RebootChoice::Yes, [&] { ++reboot_calls; });
    reboot.cancel_countdown();
    reboot.countdown_elapsed();
    check(reboot_calls == 1 && !reboot.armed(), "cancel prevents reboot");
    check(!reboot.reboot_failed(), "new choice clears stale failure");

    if (failures == 0) std::printf("install_gui_logic_test: OK\n");
    return failures == 0 ? 0 : 1;
}
