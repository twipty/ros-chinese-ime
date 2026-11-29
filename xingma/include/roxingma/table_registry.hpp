// RosXingMa - shape-code IME for ReactOS
// SPDX-License-Identifier: MIT
//
// Windows-free data model and write protocol for the P4 configuration tool.
// The Win32 adapter only performs the calls; every decision that can be
// asserted on a Linux host lives here (XINGMA-PLAN §4.2/§4.3/§5.3, §6.2).

#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace roxingma {
namespace config {

struct TableRecord {
    std::string id;
    std::string name;
    std::string path;             // UTF-8 absolute path of the dat file
    std::string sha256;
    std::uint32_t entry_count = 0;
    std::uint32_t code_count = 0;
    std::uint32_t max_code_len = 0;
    std::string alphabet;
    std::string source_kind = "import";    // pack | import | demo
    std::string source_format = "csv";     // csv | tsv | pack
    std::string source_name;
    std::string origin_path;
    std::string imported_at;
    std::string license;
    std::string license_path;
    std::string upstream_notice;   // third-party rights notice, verbatim
    std::uint32_t order = 0;
};

struct UserSettings {
    std::string active_table;               // empty = no active table
    std::uint32_t revision = 0;
    std::uint32_t switch_mode = 0;
    std::uint32_t emit_raw_on_no_match = 1;
};

// XINGMA-PLAN §6.2 exit-code matrix.
enum class ExitCode : int {
    Ok = 0,
    Usage = 1,
    Parse = 2,
    Verify = 3,
    Io = 4,
    Exists = 5,
    Format = 6,
    Permission = 7,
};

// §4.2: [a-z0-9][a-z0-9_-]{0,31}
inline bool valid_table_id(std::string_view id) {
    if (id.empty() || id.size() > 32) return false;
    const auto alnum = [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9');
    };
    if (!alnum(id.front())) return false;
    for (const char c : id) {
        if (!alnum(c) && c != '_' && c != '-') return false;
    }
    return true;
}

inline std::string slugify(std::string_view name) {
    std::string out;
    for (const char original : name) {
        unsigned char c = static_cast<unsigned char>(original);
        if (c >= 'A' && c <= 'Z') c = static_cast<unsigned char>(c - 'A' + 'a');
        const bool ok = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9');
        if (ok && out.size() < 24) out.push_back(static_cast<char>(c));
    }
    if (out.empty()) return "table";
    if (out.front() >= '0' && out.front() <= '9') out = "table" + out;
    return out;
}

// §4.3: table file -> Tables\<id> -> ActiveTable -> Revision++.
enum class WriteStep : int {
    TableFile = 1,
    RegistryRecord = 2,
    ActiveTable = 3,
    Revision = 4,
};

inline constexpr std::array<WriteStep, 4> kWriteOrder = {
    WriteStep::TableFile, WriteStep::RegistryRecord, WriteStep::ActiveTable,
    WriteStep::Revision};

struct ActivationPlan {
    std::string active;
    std::uint32_t revision = 0;
};

// Every activation — including "no table" — advances Revision so the IME's
// seqlock read sees the change on its next check point.
inline ActivationPlan plan_activation(const UserSettings& settings,
                                      std::string_view id) {
    ActivationPlan plan;
    plan.active = std::string(id);
    plan.revision = settings.revision + 1;
    return plan;
}

inline void sort_records(std::vector<TableRecord>& records) {
    std::stable_sort(records.begin(), records.end(),
                     [](const TableRecord& a, const TableRecord& b) {
                         if (a.order != b.order) return a.order < b.order;
                         return a.id < b.id;
                     });
}

inline std::string join_path(std::string_view directory,
                             std::string_view name) {
    std::string out(directory);
    if (!out.empty() && out.back() != '\\' && out.back() != '/') out += '\\';
    out.append(name);
    return out;
}

inline std::string dat_path(std::string_view appdata, std::string_view id) {
    return join_path(join_path(appdata, "tables"), std::string(id) + ".dat");
}

inline std::string report_path(std::string_view appdata, std::string_view id) {
    return join_path(join_path(appdata, "reports"), std::string(id) + ".log");
}

// Details shown by the GUI's "详情" button. The GUI reads the registry
// directly and formats here instead of running the CLI and scraping a pipe:
// the MinGW CRT clips Chinese output when redirected, which used to leave
// only "错误码 0" visible.
inline std::string format_table_details(const TableRecord& record) {
    std::string out;
    out += "标识：" + record.id + "\n";
    out += "名称：" + record.name + "\n";
    out += "数据文件：" + record.path + "\n";
    out += "条目数：" + std::to_string(record.entry_count) + "\n";
    out += "编码数：" + std::to_string(record.code_count) + "\n";
    out += "最大码长：" + std::to_string(record.max_code_len) + "\n";
    out += "字母表：" + record.alphabet + "\n";
    out += "SHA-256：" + record.sha256 + "\n";
    out += "来源：" + record.source_kind + " / " + record.source_format + "\n";
    if (!record.source_name.empty()) {
        out += "源文件：" + record.source_name + "\n";
    }
    if (!record.imported_at.empty()) {
        out += "导入时间：" + record.imported_at + "\n";
    }
    if (!record.license.empty()) out += "许可：" + record.license + "\n";
    if (!record.upstream_notice.empty()) {
        out += "上游权利提示：" + record.upstream_notice + "\n";
    }
    return out;
}

}  // namespace config
}  // namespace roxingma
