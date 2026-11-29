// RosXingMa - shape-code IME for ReactOS
// SPDX-License-Identifier: MIT
//
// rosingma-table.exe: command-line code-table management. Shares the P4
// registry backend and libtableio with the GUI tool; no engine dependency.

#include <windows.h>

#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wtype-limits"
#endif
#define MINIZ_IMPLEMENTATION
// The pack reader only uses in-memory zip APIs. Without these guards miniz
// compiles its FILE* adapters, whose _wfopen_s entry point is absent from
// ReactOS 0.4.x msvcrt.dll (L1-015).
#define MINIZ_NO_STDIO
#define MINIZ_NO_TIME
#include "miniz.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

#include <roxingma/data_pack.hpp>
#include <roxingma/dat_writer.hpp>
#include <roxingma/sha256.hpp>
#include <roxingma/shape_table.hpp>
#include <roxingma/table_io.hpp>
#include <roxingma/table_registry.hpp>
#include <roxingma/table_registry_win.hpp>

#include <cstdint>
#include <cstdio>
#include <set>
#include <string>
#include <vector>

namespace {

using roxingma::config::ExitCode;
using roxingma::config::TableRecord;
using roxingma::config::UserSettings;
using roxingma::config::Win32TableStore;
namespace tableio = roxingma::tableio;
namespace config = roxingma::config;

std::string narrow(const wchar_t* text) {
    if (text == nullptr) return {};
    const int length = WideCharToMultiByte(CP_UTF8, 0, text, -1, nullptr, 0,
                                           nullptr, nullptr);
    if (length <= 1) return {};
    std::string out(static_cast<std::size_t>(length - 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text, -1, &out[0], length, nullptr, nullptr);
    return out;
}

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

void say(const std::string& text) {
    // stdout may be a pipe (GUI capture). wprintf depends on the CRT locale and
    // drops non-ASCII on ReactOS; write UTF-8 bytes directly so the GUI's
    // CP_UTF8 decode and a terminal both render the full message.
    std::fwrite(text.data(), 1, text.size(), stdout);
    std::fputc('\n', stdout);
    std::fflush(stdout);
}

bool read_file(const std::string& path, std::string& bytes) {
    HANDLE handle = CreateFileW(wide(path).c_str(), GENERIC_READ,
                                FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                                FILE_ATTRIBUTE_NORMAL, nullptr);
    if (handle == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER size{};
    if (!GetFileSizeEx(handle, &size) || size.QuadPart < 0 ||
        size.QuadPart > 0x7fffffffLL) {
        CloseHandle(handle);
        return false;
    }
    bytes.assign(static_cast<std::size_t>(size.QuadPart), '\0');
    bool ok = true;
    if (!bytes.empty()) {
        DWORD read = 0;
        ok = ReadFile(handle, &bytes[0], static_cast<DWORD>(bytes.size()),
                      &read, nullptr) != FALSE &&
             read == bytes.size();
    }
    CloseHandle(handle);
    return ok;
}

bool write_file(const std::string& path, const std::string& bytes) {
    HANDLE handle = CreateFileW(wide(path).c_str(), GENERIC_WRITE, 0, nullptr,
                                CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (handle == INVALID_HANDLE_VALUE) return false;
    bool ok = true;
    std::size_t written = 0;
    while (written < bytes.size()) {
        const DWORD chunk = static_cast<DWORD>(
            bytes.size() - written > 0x10000000u ? 0x10000000u
                                                 : bytes.size() - written);
        DWORD done = 0;
        if (!WriteFile(handle, bytes.data() + written, chunk, &done, nullptr) ||
            done == 0) {
            ok = false;
            break;
        }
        written += done;
    }
    CloseHandle(handle);
    return ok;
}

bool ensure_dir(const std::string& path) {
    if (CreateDirectoryW(wide(path).c_str(), nullptr) != FALSE) return true;
    return GetLastError() == ERROR_ALREADY_EXISTS;
}

// Read a zip data pack into a flat FileMap keyed by basename, matching the
// layout verify_files() expects. Only safe, bounded entries are accepted.
bool read_zip_files(const std::string& bytes, roxingma::pack::FileMap& files,
                    std::string& error) {
    mz_zip_archive zip{};
    if (mz_zip_reader_init_mem(&zip, bytes.data(), bytes.size(), 0) == MZ_FALSE) {
        error = "zip 无法解析";
        return false;
    }
    bool ok = true;
    const int count = static_cast<int>(mz_zip_reader_get_num_files(&zip));
    if (count < 1 || count > 64) {
        error = "zip 条目数异常";
        ok = false;
    }
    for (int i = 0; ok && i < count; ++i) {
        char raw[512] = {};
        if (mz_zip_reader_get_filename(&zip, i, raw, sizeof(raw)) == MZ_FALSE) {
            ok = false;
            break;
        }
        const std::string name(raw);
        const std::size_t slash = name.find_last_of("/\\");
        const std::string base =
            slash == std::string::npos ? name : name.substr(slash + 1);
        if (base.empty() || base == "." || base == ".." ||
            base.find("..") != std::string::npos || base.find(':') !=
                                                         std::string::npos ||
            name.find('\0') != std::string::npos) {
            error = "zip 条目路径不安全: " + name;
            ok = false;
            break;
        }
        static const char* const kAllowed[] = {
            "pack.ini", "LICENSE", "NOTICE.md", "SHA256SUMS", "table.csv"};
        bool allowed = false;
        for (const char* item : kAllowed) {
            if (base == item) {
                allowed = true;
                break;
            }
        }
        if (!allowed) {
            error = "zip 含非预期条目: " + name;
            ok = false;
            break;
        }
        mz_zip_archive_file_stat stat{};
        if (mz_zip_reader_file_stat(&zip, i, &stat) == MZ_FALSE ||
            stat.m_uncomp_size == 0 || stat.m_uncomp_size > 32u * 1024u *
                                                                   1024u) {
            error = "zip 条目大小异常: " + base;
            ok = false;
            break;
        }
        std::string payload(static_cast<std::size_t>(stat.m_uncomp_size), '\0');
        if (mz_zip_reader_extract_to_mem(&zip, i, payload.data(),
                                         payload.size(), 0) == MZ_FALSE) {
            error = "zip 解压失败: " + base;
            ok = false;
            break;
        }
        files.emplace_back(base, std::move(payload));
    }
    mz_zip_reader_end(&zip);
    if (ok) {
        for (const auto& item : files) {
            if (item.first == "pack.ini" || item.first == "SHA256SUMS" ||
                item.first == "LICENSE" || item.first == "NOTICE.md" ||
                item.first == "table.csv") {
                continue;
            }
            ok = false;
            break;
        }
    }
    return ok;
}

std::string basename_of(const std::string& path) {
    const std::size_t slash = path.find_last_of("\\/");
    return slash == std::string::npos ? path : path.substr(slash + 1);
}

std::string number(std::uint32_t value) {
    return std::to_string(value);
}

std::string usage() {
    return "用法：rosxingma-table <命令> [参数]\n"
           "  list                                  列出已登记表\n"
           "  import <文件.zip> --accept-third-party-license\n"
           "                                        导入 zip 数据包（= pack install）\n"
           "  activate <id> | --none                切换当前表（Revision++）\n"
           "  rename <id> <新名称>                  重命名\n"
           "  remove <id> [--force]                 移除登记（当前表需 --force）\n"
           "  verify <id>                           校验 dat\n"
           "  diagnose                              环境与注册表诊断\n"
           "  scan                                  扫描未登记的 dat\n"
           "  export <id> --out <file>              码表反导出（P5 实现）\n"
           "  pack install <文件.zip> --accept-third-party-license\n"
           "                                        导入数据包并自动设为当前表\n"
           "注：csv/tsv/txt 裸码表与已解压目录均不再支持；包内头信息必须齐全。\n"
           "退出码：0 成功 / 1 用法 / 2 解析 / 3 校验 / 4 IO / 5 已存在 / "
           "6 格式不支持 / 7 权限";
}

ExitCode cmd_list(Win32TableStore& store) {
    UserSettings settings;
    (void)store.load_settings(settings);
    std::vector<TableRecord> records;
    for (const auto& id : store.list_ids()) {
        TableRecord record;
        if (store.load_table(id, record)) records.push_back(record);
    }
    config::sort_records(records);
    say("当前表：" + (settings.active_table.empty() ? "(无)"
                                                   : settings.active_table) +
        "  Revision=" + number(settings.revision));
    for (const auto& record : records) {
        say(record.id + "\t" + record.name + "\t码长=" +
            number(record.max_code_len) + "\t条目=" +
            number(record.entry_count) +
            (record.id == settings.active_table ? "\t[生效]" : ""));
    }
    return ExitCode::Ok;
}

ExitCode cmd_pack_install(Win32TableStore& store, int argc, wchar_t** argv);

// 0.0.16: bare CSV/TSV/TXT import is gone. The only import unit is a complete
// zip data pack, validated by the shared pack installer (headers + hashes +
// license consent). Keep `import` as an alias so existing scripts still work,
// but it now delegates to exactly the same path as `pack install`.
ExitCode cmd_import(Win32TableStore& store, int argc, wchar_t** argv,
                    int start) {
    if (start >= argc) return ExitCode::Usage;
    const std::string source = narrow(argv[start]);

    bool accepted = false;
    for (int i = start + 1; i < argc; ++i) {
        const std::string arg = narrow(argv[i]);
        if (arg == "--accept-third-party-license") accepted = true;
        else {
            say("未知参数：" + arg + "。import 现在仅接受 zip 数据包。");
            return ExitCode::Usage;
        }
    }

    std::string bytes;
    const bool readable = read_file(source, bytes);
    const std::string rejected = roxingma::pack::import_policy_reject(readable, bytes);
    if (!rejected.empty()) {
        say(rejected + " 文件：" + source);
        return ExitCode::Format;
    }

    const std::wstring install = L"pack";
    const std::wstring sub = L"install";
    const std::wstring flag = L"--accept-third-party-license";
    const std::wstring stable_source = wide(source);
    wchar_t* forwarded[] = {
        argv[0], const_cast<wchar_t*>(install.data()),
        const_cast<wchar_t*>(sub.data()),
        const_cast<wchar_t*>(stable_source.data()),
        const_cast<wchar_t*>(flag.data()),
    };
    return cmd_pack_install(store, accepted ? 5 : 4, forwarded);
}

ExitCode cmd_activate(Win32TableStore& store, int argc, wchar_t** argv) {
    if (argc < 3) return ExitCode::Usage;
    std::string id = narrow(argv[2]);
    if (id == "--none") {
        id.clear();
    } else {
        TableRecord record;
        if (!store.load_table(id, record)) {
            say("表不存在：" + id);
            return ExitCode::Verify;
        }
    }
    UserSettings settings;
    (void)store.load_settings(settings);
    const auto plan = config::plan_activation(settings, id);
    settings.active_table = plan.active;
    settings.revision = plan.revision;
    if (!store.save_settings(settings)) return ExitCode::Io;
    say("当前表：" + (id.empty() ? std::string("(无)") : id) +
        "  Revision=" + number(settings.revision));
    return ExitCode::Ok;
}

ExitCode cmd_rename(Win32TableStore& store, int argc, wchar_t** argv) {
    if (argc < 4) return ExitCode::Usage;
    const std::string id = narrow(argv[2]);
    TableRecord record;
    if (!store.load_table(id, record)) {
        say("表不存在：" + id);
        return ExitCode::Verify;
    }
    record.name = narrow(argv[3]);
    if (!store.save_table(record)) return ExitCode::Io;
    say("已重命名：" + id + " -> " + record.name);
    return ExitCode::Ok;
}

ExitCode cmd_remove(Win32TableStore& store, int argc, wchar_t** argv) {
    if (argc < 3) return ExitCode::Usage;
    const std::string id = narrow(argv[2]);
    bool force = false;
    for (int i = 3; i < argc; ++i) {
        if (narrow(argv[i]) == "--force") force = true;
    }
    TableRecord record;
    if (!store.load_table(id, record)) {
        say("表不存在：" + id);
        return ExitCode::Verify;
    }
    UserSettings settings;
    (void)store.load_settings(settings);
    if (settings.active_table == id && !force) {
        say("当前生效的表不能直接移除；请先 activate 其它表或 --none。");
        return ExitCode::Verify;
    }
    const bool was_active = settings.active_table == id;
    if (!record.path.empty()) (void)DeleteFileW(wide(record.path).c_str());
    if (!store.remove_table(id)) return ExitCode::Io;
    if (was_active) {
        // Removing the active table must not leave a dangling active id.
        const auto plan = config::plan_activation(settings, std::string_view());
        settings.active_table = plan.active;
        settings.revision = plan.revision;
        if (!store.save_settings(settings)) {
            say("警告：表已移除但未能清空当前生效标记，请手动执行 activate --none");
            return ExitCode::Io;
        }
    }
    say("已移除：" + id);
    return ExitCode::Ok;
}

ExitCode cmd_verify(Win32TableStore& store, int argc, wchar_t** argv) {
    if (argc < 3) return ExitCode::Usage;
    const std::string id = narrow(argv[2]);
    TableRecord record;
    if (!store.load_table(id, record)) {
        say("表不存在：" + id);
        return ExitCode::Verify;
    }
    std::string bytes;
    if (!read_file(record.path, bytes)) {
        say("dat 文件缺失：" + record.path);
        return ExitCode::Io;
    }
    roxingma::ShapeTable table;
    const std::size_t count = table.load_dat(bytes);
    if (count == 0) {
        say("dat 校验失败：" + record.path);
        return ExitCode::Verify;
    }
    say("校验通过：" + id + " 条目=" + std::to_string(count));
    return ExitCode::Ok;
}

ExitCode cmd_diagnose(Win32TableStore& store) {
    std::string appdata;
    (void)store.appdata_dir(appdata);
    UserSettings settings;
    (void)store.load_settings(settings);
    say("用户目录：" + appdata);
    say("当前表：" + (settings.active_table.empty() ? "(无)"
                                                   : settings.active_table));
    say("Revision=" + number(settings.revision));
    say("登记表数=" + number(static_cast<std::uint32_t>(
                          store.list_ids().size())));
    return ExitCode::Ok;
}

ExitCode cmd_scan(Win32TableStore& store) {
    std::string appdata;
    if (!store.appdata_dir(appdata)) return ExitCode::Permission;
    const std::string tables_dir = config::join_path(appdata, "tables");
    WIN32_FIND_DATAW found{};
    HANDLE handle = FindFirstFileW(wide(config::join_path(tables_dir, "*.dat"))
                                       .c_str(),
                                   &found);
    if (handle == INVALID_HANDLE_VALUE) {
        say("tables 目录不可读或为空。");
        return ExitCode::Ok;
    }
    int reported = 0;
    do {
        const std::string name = narrow(found.cFileName);
        if (name.size() <= 4) continue;
        const std::string id = name.substr(0, name.size() - 4);
        TableRecord record;
        if (!config::valid_table_id(id) || !store.load_table(id, record)) {
            say("未登记：" + name);
            ++reported;
        }
    } while (FindNextFileW(handle, &found) != FALSE);
    FindClose(handle);
    if (reported == 0) say("无未登记 dat。");
    return ExitCode::Ok;
}

ExitCode cmd_pack_install(Win32TableStore& store, int argc, wchar_t** argv) {
    if (argc < 4) return ExitCode::Usage;
    const std::string dir = narrow(argv[3]);
    bool accepted = false;
    for (int i = 4; i < argc; ++i) {
        const std::string arg = narrow(argv[i]);
        if (arg == "--accept-third-party-license") accepted = true;
        else {
            say("unknown argument: " + arg);
            return ExitCode::Usage;
        }
    }
    if (!accepted) {
        say("pack install requires --accept-third-party-license");
        return ExitCode::Usage;
    }

    const auto plain = [](const std::string& value) {
        return !value.empty() && value != "." && value != ".." &&
               value.find('/') == std::string::npos &&
               value.find('\\') == std::string::npos &&
               value.find("..") == std::string::npos;
    };
    // 0.0.16: zip archive is the only import unit. Extracted directories are
    // rejected so every import goes through one validated, hash-checked path.
    std::string source_bytes;
    const bool readable = read_file(dir, source_bytes);
    const std::string rejected = roxingma::pack::import_policy_reject(readable, source_bytes);
    if (!rejected.empty()) {
        say(rejected + " 文件：" + dir);
        return ExitCode::Format;
    }
    roxingma::pack::FileMap files;
    std::string zip_error;
    if (!read_zip_files(source_bytes, files, zip_error)) {
        say("数据包读取失败: " + zip_error);
        return ExitCode::Verify;
    }

    const auto file_bytes = [&](const std::string& name,
                                std::string& bytes) -> bool {
        for (const auto& item : files) {
            if (item.first == name) {
                bytes = item.second;
                return true;
            }
        }
        return false;
    };

    std::string ini_bytes;
    if (!file_bytes("pack.ini", ini_bytes)) {
        say("pack.ini missing");
        return ExitCode::Io;
    }
    roxingma::pack::PackInfo info;
    std::string error;
    if (!roxingma::pack::parse_pack_ini(ini_bytes, info, &error)) {
        say("pack.ini: " + error);
        return ExitCode::Verify;
    }
    if (!plain(info.data_file) || !plain(info.license_file)) {
        say("pack path unsafe");
        return ExitCode::Verify;
    }

    const auto verified = roxingma::pack::verify_files(files, info);
    if (!verified.ok) {
        say("pack verify failed: " + verified.error);
        return ExitCode::Verify;
    }

    std::string csv_bytes;
    for (const auto& item : files) {
        if (item.first == info.data_file) csv_bytes = item.second;
    }
    tableio::ParseOptions parse_options;
    parse_options.name = info.display_name;
    parse_options.max_code_len = info.max_code_len;
    const auto parsed =
        tableio::parse(csv_bytes, tableio::Format::Csv, parse_options);
    if (!parsed.ok) {
        say("csv parse failed: " + parsed.error);
        return ExitCode::Parse;
    }
    const std::vector<tableio::RawEntry> entries =
        tableio::normalize(parsed.entries);
    tableio::DatOptions dat_options;
    dat_options.name = info.display_name;
    dat_options.alphabet = info.alphabet;
    dat_options.max_code_len = info.max_code_len;
    dat_options.auto_commit = info.auto_commit;
    dat_options.source = info.pack_id;
    const auto dat = tableio::build_dat(entries, dat_options);
    if (!dat.ok) {
        say("dat build failed: " + dat.error);
        return ExitCode::Verify;
    }

    std::string appdata;
    if (!store.appdata_dir(appdata)) return ExitCode::Permission;
    const std::string tables_dir = config::join_path(appdata, "tables");
    const std::string packs_root = config::join_path(appdata, "packs");
    const std::string packs_dir = config::join_path(packs_root, info.pack_id);
    if (!ensure_dir(appdata) || !ensure_dir(tables_dir) ||
        !ensure_dir(packs_root) || !ensure_dir(packs_dir)) {
        return ExitCode::Permission;
    }
    const std::string path = config::dat_path(appdata, info.pack_id);
    const std::string temporary = path + ".tmp";
    if (!write_file(temporary, dat.bytes) ||
        !MoveFileExW(wide(temporary).c_str(), wide(path).c_str(),
                     MOVEFILE_REPLACE_EXISTING)) {
        return ExitCode::Io;
    }
    for (const auto& item : files) {
        if (item.first == info.license_file || item.first == "NOTICE.md") {
            if (!write_file(config::join_path(packs_dir, item.first),
                            item.second)) {
                return ExitCode::Io;
            }
        }
    }

    std::uint32_t max_order = 0;
    for (const auto& other_id : store.list_ids()) {
        TableRecord other;
        if (store.load_table(other_id, other) && other.order > max_order) {
            max_order = other.order;
        }
    }
    std::set<std::string> distinct_codes;
    for (const auto& entry : entries) distinct_codes.insert(entry.code);

    TableRecord record;
    record.id = info.pack_id;
    record.name = info.display_name;
    record.path = path;
    record.sha256 = roxingma::sha256_hex(dat.bytes);
    record.entry_count = static_cast<std::uint32_t>(entries.size());
    record.code_count = static_cast<std::uint32_t>(distinct_codes.size());
    record.max_code_len = info.max_code_len;
    record.alphabet = info.alphabet;
    record.source_kind = "pack";
    record.source_format = "csv";
    record.source_name = basename_of(info.data_file);
    record.origin_path = dir;
    record.order = max_order + 1;
    record.license = info.license;
    record.license_path = packs_dir;
    record.upstream_notice = info.upstream_notice;
    if (!store.save_table(record)) {
        say("registry write failed, dat already written: " + path);
        return ExitCode::Io;
    }

    UserSettings settings;
    (void)store.load_settings(settings);
    const auto plan = config::plan_activation(settings, info.pack_id);
    settings.active_table = plan.active;
    settings.revision = plan.revision;
    if (!store.save_settings(settings)) {
        say("activation failed; table registered: " + info.pack_id);
        return ExitCode::Io;
    }
    say("pack installed: " + info.pack_id +
        " entries=" + std::to_string(entries.size()) +
        " revision=" + number(settings.revision));
    return ExitCode::Ok;
}

}  // namespace

int wmain(int argc, wchar_t** argv) {
    if (argc < 2) {
        say(usage());
        return static_cast<int>(ExitCode::Usage);
    }
    const std::string command = narrow(argv[1]);
    Win32TableStore store;

    ExitCode result = ExitCode::Usage;
    if (command == "list") {
        result = cmd_list(store);
    } else if (command == "import") {
        result = cmd_import(store, argc, argv, 2);
    } else if (command == "activate") {
        result = cmd_activate(store, argc, argv);
    } else if (command == "rename") {
        result = cmd_rename(store, argc, argv);
    } else if (command == "remove") {
        result = cmd_remove(store, argc, argv);
    } else if (command == "verify") {
        result = cmd_verify(store, argc, argv);
    } else if (command == "diagnose") {
        result = cmd_diagnose(store);
    } else if (command == "scan") {
        result = cmd_scan(store);
    } else if (command == "export") {
        say("码表反导出将在 P5 实现。");
        result = ExitCode::Format;
    } else if (command == "pack") {
        if (argc >= 3 && narrow(argv[2]) == "install") {
            result = cmd_pack_install(store, argc, argv);
        } else {
            say(usage());
            result = ExitCode::Usage;
        }
    } else if (command == "--help" || command == "help") {
        say(usage());
        result = ExitCode::Ok;
    } else {
        say(usage());
    }
    return static_cast<int>(result);
}
