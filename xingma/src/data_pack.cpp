// RosXingMa - shape-code IME for ReactOS
// SPDX-License-Identifier: MIT

#include <roxingma/data_pack.hpp>

#include <roxingma/sha256.hpp>
#include <roxingma/table_io.hpp>
#include <roxingma/table_registry.hpp>

#include <algorithm>
#include <cctype>
#include <map>

namespace roxingma {
namespace pack {
namespace {

std::string trimmed(std::string_view value) {
    std::size_t begin = 0;
    std::size_t end = value.size();
    while (begin < end && std::isspace(static_cast<unsigned char>(value[begin])))
        ++begin;
    while (end > begin &&
           std::isspace(static_cast<unsigned char>(value[end - 1])))
        --end;
    return std::string(value.substr(begin, end - begin));
}

std::string lower(std::string_view value) {
    std::string out(value);
    for (char& c : out) {
        c = static_cast<char>(
            std::tolower(static_cast<unsigned char>(c)));
    }
    return out;
}

bool yes(std::string_view value) { return lower(value) == "yes"; }

bool is_hex_sha256(const std::string& value) {
    if (value.size() != 64) return false;
    for (const char c : value) {
        if (!std::isxdigit(static_cast<unsigned char>(c))) return false;
    }
    return true;
}

bool three_part_version(const std::string& value) {
    std::size_t dots = 0;
    std::size_t digits = 0;
    for (const char c : value) {
        if (c == '.') ++dots;
        else if (std::isdigit(static_cast<unsigned char>(c))) ++digits;
        else return false;
    }
    return dots == 2 && digits >= 3;
}

bool fail(std::string* error, const char* message) {
    if (error != nullptr) *error = message;
    return false;
}

}  // namespace

bool parse_pack_ini(std::string_view text, PackInfo& out, std::string* error) {
    out = PackInfo{};
    std::map<std::string, std::map<std::string, std::string>> sections;
    std::string section;
    std::size_t cursor = 0;
    while (cursor <= text.size()) {
        const std::size_t end = text.find('\n', cursor);
        const std::string line = trimmed(text.substr(
            cursor, end == std::string_view::npos ? std::string_view::npos
                                                  : end - cursor));
        if (!line.empty() && line.front() != ';' && line.front() != '#') {
            if (line.front() == '[' && line.back() == ']') {
                section = lower(std::string_view(line).substr(1, line.size() - 2));
                // Register the section even when empty: a section whose only
                // key was removed must report that key as missing, not be
                // misreported as a missing section.
                (void)sections[section];
            } else {
                const std::size_t equals = line.find('=');
                if (equals != std::string::npos && !section.empty()) {
                    sections[section][trimmed(std::string_view(line).substr(
                        0, equals))] = trimmed(std::string_view(line).substr(
                        equals + 1));
                }
            }
        }
        if (end == std::string_view::npos) break;
        cursor = end + 1;
    }
    const auto get = [&](const char* name, const char* key) -> std::string {
        const auto s = sections.find(name);
        if (s == sections.end()) return {};
        const auto k = s->second.find(key);
        return k == s->second.end() ? std::string() : k->second;
    };

    if (sections.find("pack") == sections.end() ||
        sections.find("license") == sections.end() ||
        sections.find("table") == sections.end() ||
        sections.find("install") == sections.end()) {
        return fail(error, "pack.ini section missing");
    }

    // Every key marked required in DATA-PACK-SPEC §3.2 must be present and
    // non-empty. Report the exact qualified key so a user can fix the pack
    // instead of guessing which field is missing.
    static const char* const kRequiredKeys[] = {
        "pack.FormatVersion",     "pack.PackId",
        "pack.PackVersion",       "pack.DisplayName",
        "license.License",        "license.LicenseFile",
        "license.SourceUrl",      "license.Redistributable",
        "license.Warranty",       "table.SourceFormat",
        "table.DataFile",         "table.DataSha256",
        "table.MaxCodeLen",       "table.Alphabet",
        "table.AutoCommit",       "install.ConsentRequired",
    };
    for (const char* qualified : kRequiredKeys) {
        const std::string key(qualified);
        const std::size_t dot = key.find('.');
        if (dot == std::string::npos) continue;
        const std::string section = key.substr(0, dot);
        const std::string name = key.substr(dot + 1);
        if (get(section.c_str(), name.c_str()).empty()) {
            if (error != nullptr) {
                *error = std::string("pack.ini missing required key: ") +
                         qualified;
            }
            return false;
        }
    }

    if (get("pack", "FormatVersion") != "1") {
        return fail(error, "pack.ini FormatVersion");
    }
    out.pack_id = get("pack", "PackId");
    out.pack_version = get("pack", "PackVersion");
    out.display_name = get("pack", "DisplayName");
    if (!config::valid_table_id(out.pack_id) ||
        !three_part_version(out.pack_version) || out.display_name.empty()) {
        return fail(error, "pack.ini identity");
    }
    out.license = get("license", "License");
    out.license_file = get("license", "LicenseFile");
    out.source_url = get("license", "SourceUrl");
    out.source_commit = get("license", "SourceCommit");
    out.upstream_notice = get("license", "UpstreamNotice");
    out.redistributable = yes(get("license", "Redistributable"));
    if ((out.license != "MIT" && out.license != "Unlicense") ||
        out.license_file.empty() || out.source_url.empty() ||
        !out.redistributable || get("license", "Warranty") != "none") {
        return fail(error, "pack.ini license");
    }
    out.data_file = get("table", "DataFile");
    out.data_sha256 = lower(get("table", "DataSha256"));
    const std::string count = get("table", "EntryCountExpect");
    const std::string code_len = get("table", "MaxCodeLen");
    out.alphabet = get("table", "Alphabet");
    if (out.data_file.empty() || !is_hex_sha256(out.data_sha256) ||
        get("table", "SourceFormat") != "csv") {
        return fail(error, "pack.ini table");
    }
    if (!count.empty()) {
        for (const char c : count) {
            if (!std::isdigit(static_cast<unsigned char>(c)))
                return fail(error, "pack.ini entry count");
        }
        try {
            out.entry_count_expect = static_cast<std::uint32_t>(
                std::stoull(count));
        } catch (...) {
            return fail(error, "pack.ini entry count");
        }
    }
    if (code_len.empty() || code_len.size() > 1 ||
        !std::isdigit(static_cast<unsigned char>(code_len.front()))) {
        return fail(error, "pack.ini MaxCodeLen");
    }
    out.max_code_len = static_cast<std::uint8_t>(code_len.front() - '0');
    if (out.max_code_len < 1 || out.max_code_len > 8 || out.alphabet.size() < 2) {
        return fail(error, "pack.ini table parameters");
    }
    const std::string auto_commit = get("table", "AutoCommit");
    if (auto_commit == "0" || auto_commit == "1" || auto_commit == "2") {
        out.auto_commit = static_cast<std::uint8_t>(auto_commit.front() - '0');
    } else {
        return fail(error, "pack.ini AutoCommit");
    }
    for (const char c : out.alphabet) {
        if (c < 'a' || c > 'y') return fail(error, "pack.ini alphabet");
    }
    if (!yes(get("install", "ConsentRequired"))) {
        return fail(error, "pack.ini consent");
    }
    out.consent_required = true;
    return true;
}

VerifyResult verify_files(const FileMap& files, const PackInfo& info) {
    VerifyResult result;
    const auto find = [&](std::string_view name) -> const std::string* {
        for (const auto& item : files) {
            if (item.first == name) return &item.second;
        }
        return nullptr;
    };
    const std::string* sums_text = find("SHA256SUMS");
    const std::string* csv = find(info.data_file);
    const std::string* license = find(info.license_file);
    const std::string* notice = find("NOTICE.md");
    const std::string* manifest = find("pack.ini");
    if (sums_text == nullptr || csv == nullptr || license == nullptr ||
        notice == nullptr || manifest == nullptr) {
        result.error = "pack file missing";
        return result;
    }

    std::map<std::string, std::string> expected;
    std::size_t cursor = 0;
    while (cursor <= sums_text->size()) {
        const std::size_t end = sums_text->find('\n', cursor);
        const std::string line = trimmed(std::string_view(
            sums_text->data() + cursor,
            end == std::string::npos ? sums_text->size() - cursor
                                     : end - cursor));
        if (line.size() > 66) {
            const std::string hash = lower(line.substr(0, 64));
            std::size_t name_at = 64;
            while (name_at < line.size() &&
                   (line[name_at] == ' ' || line[name_at] == '*'))
                ++name_at;
            const std::string name = line.substr(name_at);
            if (is_hex_sha256(hash) && !name.empty()) expected[name] = hash;
        }
        if (end == std::string::npos) break;
        cursor = end + 1;
    }
    for (const char* name : {info.data_file.c_str(), info.license_file.c_str(),
                             "NOTICE.md"}) {
        const auto it = expected.find(name);
        const std::string* bytes = find(name);
        if (it == expected.end() || bytes == nullptr ||
            it->second != lower(roxingma::sha256_hex(*bytes))) {
            result.error = "pack SHA256SUMS mismatch";
            return result;
        }
    }
    const std::string csv_sha = lower(roxingma::sha256_hex(*csv));
    if (csv_sha != info.data_sha256) {
        result.error = "pack DataSha256 mismatch";
        return result;
    }

    tableio::ParseOptions options;
    options.name = info.display_name;
    options.max_code_len = info.max_code_len;
    const tableio::ParseResult parsed =
        tableio::parse(*csv, tableio::Format::Csv, options);
    if (!parsed.ok) {
        result.error = parsed.error;
        return result;
    }
    const std::vector<tableio::RawEntry> entries =
        tableio::normalize(parsed.entries);
    if (entries.empty()) {
        result.error = "pack has no entries";
        return result;
    }
    if (parsed.max_code_len > info.max_code_len) {
        result.error = "pack MaxCodeLen exceeded";
        return result;
    }
    for (const auto& entry : entries) {
        for (const char c : entry.code) {
            if (info.alphabet.find(c) == std::string::npos) {
                result.error = "pack alphabet exceeded";
                return result;
            }
        }
    }
    if (info.entry_count_expect != 0) {
        const std::size_t expect = info.entry_count_expect;
        const std::size_t tolerance = std::max<std::size_t>(1, expect / 100);
        const std::size_t actual = entries.size();
        const std::size_t delta = actual > expect ? actual - expect
                                                  : expect - actual;
        if (delta > tolerance) {
            result.error = "pack entry count out of tolerance";
            return result;
        }
    }
    result.entry_count = entries.size();
    result.ok = true;
    return result;
}

std::string import_policy_reject(bool readable, const std::string& bytes) {
    if (!readable) {
        return "仅支持 zip 数据包；无法读取文件或路径为目录。";
    }
    const bool is_zip =
        bytes.size() >= 4 && bytes[0] == 'P' && bytes[1] == 'K' &&
        (bytes[2] == 3 || bytes[2] == 5 || bytes[2] == 7) &&
        (bytes[3] == 4 || bytes[3] == 6 || bytes[3] == 8);
    if (!is_zip) {
        return "仅支持 zip 打包格式的码表；csv/tsv/txt 裸码表不再支持导入。";
    }
    return {};
}

}  // namespace pack
}  // namespace roxingma
