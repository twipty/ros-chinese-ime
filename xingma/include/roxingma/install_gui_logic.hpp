// RosXingMa - shape-code IME for ReactOS
// SPDX-License-Identifier: MIT
//
// Windows-free decision layer for the GUI installer shell. The Win32 adapter
// owns controls, pipes and the message loop; this header owns only text
// assembly and state decisions so the Linux host can assert them. No registry
// or filesystem write belongs here — the CLI remains the single installer.

#pragma once

#include <functional>
#include <string>
#include <string_view>
#include <utility>

// Single spelling of the payload name, reused by the adapter's file check.
#define ROSXINGMA_IME_FILE_W L"rosxingma.ime"

namespace roxingma {
namespace installer {
namespace gui {

struct WindowTexts {
    std::wstring title;
    std::wstring version_label;
    std::wstring install_label;
    std::wstring uninstall_label;
    std::wstring status_label;
    std::wstring agreement_label;
    std::wstring view_license_label;
    std::wstring delete_data_label;
};

// One version string in, every visible surface out. Never hardcode a second
// literal in the adapter.
inline WindowTexts make_window_texts(std::wstring_view version) {
    WindowTexts out;
    out.title = L"RosXingMa " + std::wstring(version) + L" 安装器";
    out.version_label = L"版本：" + std::wstring(version);
    out.install_label = L"安装 RosXingMa";
    out.uninstall_label = L"卸载 RosXingMa";
    out.status_label = L"查看状态";
    out.agreement_label = L"我已阅读并同意许可协议";
    out.view_license_label = L"查看协议";
    out.delete_data_label = L"卸载时同时删除我的码表（默认不勾）";
    return out;
}

// version.h is an RC-style narrow literal; convert once at the call site.
inline WindowTexts make_window_texts(const char* version) {
    if (version == nullptr) return make_window_texts(L"");
    std::wstring wide;
    for (const char* p = version; *p != '\0'; ++p) {
        wide.push_back(static_cast<wchar_t>(static_cast<unsigned char>(*p)));
    }
    return make_window_texts(std::wstring_view(wide));
}

// The install gate is re-evaluated on every launch; it is never persisted.
class AgreementState {
public:
    void set_checked(bool checked) noexcept { checked_ = checked; }
    bool install_enabled() const noexcept { return checked_; }
    bool checked() const noexcept { return checked_; }

private:
    bool checked_ = false;
};

// BS_AUTOCHECKBOX + WS_TABSTOP (#DEF-001 in the pinyin shell: a manual
// checkbox that the adapter never BM_SETCHECKs cannot be toggled).
struct AgreementControlSpec {
    bool auto_toggle;
    bool keyboard_focusable;
};

inline constexpr AgreementControlSpec agreement_control_spec() noexcept {
    return {true, true};
}

inline std::wstring format_whatsnew(std::wstring_view body) {
    return L"本版更新：\n" + std::wstring(body);
}

// Compliance (XINGMA-PLAN §7): the main package carries no code table. This
// is a static guide only — no download URL, no "one-click get", no detection
// that triggers a fetch. Asserted by tests so a later edit cannot turn it
// into an acquisition entry point.
inline std::wstring_view table_hint_message() noexcept {
    return L"码表提示：默认不附带码表。若需 86 版，请勾选下方的"
           L"「附带安装 86 版形码数据包」，阅读并同意第三方许可后才会从远端获取。\n"
           L"不会后台静默下载，也不提供其它码表的下载入口。";
}

// --- 0.0.10: optional 86 data pack ---------------------------------------
// The pack checkbox is never pre-checked; the consent window has its own
// separate "I agree" gate. Both must be true before any network activity.
class PackConsentState {
public:
    void set_checked(bool checked) noexcept { checked_ = checked; }
    void set_accepted(bool accepted) noexcept { accepted_ = accepted; }
    bool checked() const noexcept { return checked_; }
    bool accepted() const noexcept { return accepted_; }
    bool ready() const noexcept { return checked_ && accepted_; }

private:
    bool checked_ = false;
    bool accepted_ = false;
};

inline std::wstring_view pack_hint_message() noexcept {
    return L"可选：附带安装 86 版形码数据包。勾选后会显示第三方许可与权利提示，"
           L"同意后才从远端获取；获取失败会给出下载页面。";
}

inline std::wstring pack_failure_message(std::wstring_view stage, int code) {
    return L"附带码表失败（" + std::wstring(stage) + L"，错误码 " +
           std::to_wstring(code) + L"）。请从下载页面手动获取数据包。";
}

// Only the five pack files may leave the downloaded archive. Names are
// compared by basename so the archive's top-level directory is irrelevant.
inline bool pack_entry_allowed(std::string_view name) noexcept {
    const std::size_t slash = name.find_last_of("/\\");
    const std::string_view base =
        slash == std::string_view::npos ? name : name.substr(slash + 1);
    return base == "pack.ini" || base == "table.csv" || base == "LICENSE" ||
           base == "NOTICE.md" || base == "SHA256SUMS";
}

// --- install progress and reentrancy ------------------------------------
// MinGW CRT clips Chinese characters when CLI stdout is redirected to a pipe,
// leaving only "[1/4]". The adapter parses the number and renders the wording
// from here, so the GUI never depends on the CLI's piped Chinese labels.
inline constexpr int kInstallStepCount = 4;

inline int parse_install_step(std::wstring_view line) noexcept {
    std::size_t pos = 0;
    while (pos < line.size() &&
           (line[pos] == L' ' || line[pos] == L'\t' || line[pos] == L'\r')) {
        ++pos;
    }
    if (pos + 5 > line.size() || line[pos] != L'[') return 0;
    const wchar_t first = line[pos + 1];
    if (first < L'0' || first > L'9' || line[pos + 2] != L'/') return 0;
    std::size_t end = pos + 3;
    int total = 0;
    while (end < line.size() && line[end] >= L'0' && line[end] <= L'9') {
        total = total * 10 + (line[end] - L'0');
        ++end;
    }
    if (total <= 0 || end >= line.size() || line[end] != L']') return 0;
    const int step = first - L'0';
    return step >= 1 && step <= total ? step : 0;
}

inline std::wstring install_step_message(int step) {
    switch (step) {
        case 1: return L"步骤 1/4：拷贝输入法模块与工具…";
        case 2: return L"步骤 2/4：注册输入法布局…";
        case 3: return L"步骤 3/4：写入安装信息…";
        case 4: return L"步骤 4/4：创建开始菜单入口…";
        default: return L"正在安装…";
    }
}

inline std::wstring_view pack_progress_message(int step) noexcept {
    switch (step) {
        case 1: return L"附带码表 1/3：正在下载数据包…";
        case 2: return L"附带码表 2/3：正在校验并解压…";
        case 3: return L"附带码表 3/3：正在导入并激活…";
        default: return L"正在处理附带码表…";
    }
}

// A single operation at a time. begin() rejects a second caller so a hidden
// control or a re-entrant message loop cannot start two installations.
class BusyState {
public:
    bool begin() noexcept {
        if (busy_) return false;
        busy_ = true;
        return true;
    }
    void end() noexcept { busy_ = false; }
    bool busy() const noexcept { return busy_; }

private:
    bool busy_ = false;
};

// Uninstall: user data is kept unless the box is explicitly checked.
inline constexpr bool kDeleteUserDataByDefault = false;

struct Availability {
    bool install = false;
    bool uninstall = false;
    bool status = false;
};

// The GUI is a same-directory shell: install needs both payload and CLI;
// uninstall and status only need the CLI (which removes system32 itself).
inline Availability evaluate_availability(bool ime_present,
                                          bool cli_present) noexcept {
    Availability out;
    out.status = cli_present;
    out.uninstall = cli_present;
    out.install = ime_present && cli_present;
    return out;
}

inline std::wstring readiness_message(const Availability& available) {
    if (!available.status) {
        return L"未找到 install-rosxingma.exe。请将它与本程序及 "
               ROSXINGMA_IME_FILE_W L" 放在同一目录后重新启动安装器。";
    }
    if (!available.install) {
        return L"未找到 " ROSXINGMA_IME_FILE_W
               L"，安装按钮不可用；卸载与状态仍可使用。";
    }
    return L"已就绪。请先勾选同意许可协议后再安装。";
}

inline std::wstring result_message(std::wstring_view action, bool ok,
                                   int exit_code) {
    std::wstring out(action);
    out += ok ? L"完成。" : L"失败。";
    out += L"（错误码 " + std::to_wstring(exit_code) + L"）";
    return out;
}

// --- completion / reboot -------------------------------------------------
enum class RebootChoice { No, Yes };

// MB_YESNO returns IDYES=6 / IDNO=7. Kept numeric here so the decision layer
// stays Windows-free and the mapping is unit-testable on the host.
inline RebootChoice reboot_choice_from_answer(int answer) noexcept {
    return answer == 6 ? RebootChoice::Yes : RebootChoice::No;
}

inline constexpr int kRebootCountdownSeconds = 10;

inline std::wstring_view reboot_prompt_message() noexcept {
    return L"安装完成。输入法需重启系统后生效。是否立即重启？\n"
           L"选择「否」可稍后手动重启，安装器将自动关闭。";
}

inline std::wstring reboot_countdown_message(int seconds) {
    return L"系统将在 " + std::to_wstring(seconds) + L" 秒后重启…";
}

inline std::wstring_view reboot_failure_message() noexcept {
    return L"安装已完成，但自动重启失败。请手动执行 shutdown /r 后生效。";
}

// A completed install closes the installer whatever the reboot answer is; a
// failed install keeps the window open so the error stays readable.
inline bool should_close_after_install(bool install_ok) noexcept {
    return install_ok;
}

// Choosing Yes only arms the countdown; the reboot API runs when it elapses
// and never twice. Cancel disarms it, and a fresh choice clears a stale
// failure flag so a later run does not inherit the previous result.
class RebootController {
public:
    void run_choice(RebootChoice choice, std::function<void()> on_reboot) {
        choice_ = choice;
        on_reboot_ = std::move(on_reboot);
        armed_ = choice == RebootChoice::Yes;
        elapsed_ = false;
        reboot_failed_ = false;
    }
    void cancel_countdown() noexcept { armed_ = false; }
    void countdown_elapsed() {
        if (!armed_ || elapsed_) return;
        elapsed_ = true;
        if (on_reboot_) on_reboot_();
    }
    void note_reboot_failed() noexcept { reboot_failed_ = true; }
    bool reboot_failed() const noexcept { return reboot_failed_; }
    RebootChoice choice() const noexcept { return choice_; }
    bool armed() const noexcept { return armed_; }

private:
    RebootChoice choice_ = RebootChoice::No;
    std::function<void()> on_reboot_;
    bool armed_ = false;
    bool elapsed_ = false;
    bool reboot_failed_ = false;
};

}  // namespace gui
}  // namespace installer
}  // namespace roxingma
