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
#include <vector>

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
           L"「附带安装 86 版形码数据包」，阅读并同意第三方许可后才会获取并安装。\n"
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
           L"同意后优先使用安装器同目录中哈希匹配的码表包，否则从远端获取；"
           L"获取失败会给出下载页面。";
}

// --- 0.0.17: local pack discovery by SHA-256 whitelist -------------------
// The whitelist is compiled into setup.exe (semicolon-separated 64-hex
// digests). Parsing drops malformed entries and normalizes the rest so a
// single spelling is compared at runtime. No filesystem access here: the
// Win32 adapter enumerates *.zip and feeds each digest to pack_hash_allowed().
inline std::vector<std::string> parse_sha256_whitelist(std::string_view spec) {
    std::vector<std::string> out;
    std::size_t start = 0;
    while (start <= spec.size()) {
        const std::size_t comma = spec.find(';', start);
        const std::size_t stop =
            comma == std::string_view::npos ? spec.size() : comma;
        std::string_view item = spec.substr(start, stop - start);
        while (!item.empty() && (item.front() == ' ' || item.front() == '\t')) {
            item.remove_prefix(1);
        }
        while (!item.empty() && (item.back() == ' ' || item.back() == '\t')) {
            item.remove_suffix(1);
        }
        if (item.size() == 64) {
            std::string normalized;
            normalized.reserve(64);
            bool hex = true;
            for (const char ch : item) {
                const char lower =
                    ch >= 'A' && ch <= 'F' ? static_cast<char>(ch - 'A' + 'a') : ch;
                if ((lower >= '0' && lower <= '9') ||
                    (lower >= 'a' && lower <= 'f')) {
                    normalized.push_back(lower);
                } else {
                    hex = false;
                    break;
                }
            }
            if (hex) out.push_back(std::move(normalized));
        }
        if (comma == std::string_view::npos) break;
        start = comma + 1;
    }
    return out;
}

inline bool pack_hash_allowed(std::string_view digest,
                              const std::vector<std::string>& whitelist) noexcept {
    if (digest.size() != 64) return false;
    for (const std::string& allowed : whitelist) {
        if (allowed.size() != 64) continue;
        bool same = true;
        for (std::size_t i = 0; i < 64; ++i) {
            const char a = digest[i];
            const char b = allowed[i];
            const char la = a >= 'A' && a <= 'F' ? static_cast<char>(a - 'A' + 'a') : a;
            const char lb = b >= 'A' && b <= 'F' ? static_cast<char>(b - 'A' + 'a') : b;
            if (la != lb) {
                same = false;
                break;
            }
        }
        if (same) return true;
    }
    return false;
}

inline std::wstring pack_local_source_message(bool local_hit,
                                              std::wstring_view file_name) {
    if (local_hit) {
        return L"附带码表：使用同目录本地副本 " + std::wstring(file_name);
    }
    return L"附带码表：同目录无匹配副本，改从远端获取…";
}

struct PackCandidate {
    std::string hash;       // normalized lowercase SHA-256
    std::wstring file_name; // full path of the same-directory zip
};

// Multiple whitelist entries mean multiple distinct tables; import all of
// them. Copies sharing one hash are the same table under another name, so
// only the first occurrence is kept.
inline std::vector<PackCandidate> unique_pack_candidates(
    const std::vector<PackCandidate>& candidates) {
    std::vector<PackCandidate> out;
    for (const PackCandidate& candidate : candidates) {
        if (candidate.hash.size() != 64) continue;
        bool seen = false;
        for (const PackCandidate& kept : out) {
            if (kept.hash == candidate.hash) {
                seen = true;
                break;
            }
        }
        if (!seen) out.push_back(candidate);
    }
    return out;
}

inline std::wstring pack_local_candidates_message(int count) {
    return L"附带码表：同目录发现 " + std::to_wstring(count) +
           L" 个匹配的数据包，将逐个导入。";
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

// The completion dialog used to append raw CLI stdout, whose Chinese labels
// are clipped by the MinGW CRT into bare "[n/4]" lines. Those lines carry no
// information (the GUI already rendered the Chinese step text) and look like
// an error to the user. Drop progress-marker-only lines, keep real text.
inline std::wstring visible_cli_output(std::wstring_view output) {
    std::wstring kept;
    std::size_t start = 0;
    while (start <= output.size()) {
        const std::size_t end = output.find(L'\n', start);
        const std::size_t stop = end == std::wstring_view::npos ? output.size() : end;
        std::wstring_view line = output.substr(start, stop - start);
        if (!line.empty() && line.back() == L'\r') line.remove_suffix(1);
        if (parse_install_step(line) == 0) {
            bool printable = false;
            for (const wchar_t ch : line) {
                if (ch != L' ' && ch != L'\t') {
                    printable = true;
                    break;
                }
            }
            if (printable) {
                if (!kept.empty()) kept += L'\n';
                kept.append(line);
            }
        }
        if (end == std::wstring_view::npos) break;
        start = end + 1;
    }
    return kept;
}

inline std::wstring_view pack_progress_message(int step) noexcept {
    switch (step) {
    case 1: return L"附带码表 1/3：正在获取数据包…";
    case 2: return L"附带码表 2/3：正在校验数据包…";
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
