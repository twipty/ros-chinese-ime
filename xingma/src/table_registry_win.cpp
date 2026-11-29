// RosXingMa - shape-code IME for ReactOS
// SPDX-License-Identifier: MIT
//
// Win32 registry backend for the P4 configuration tool. Only HKCU is touched.

#include <roxingma/table_registry_win.hpp>

#include <windows.h>
#include <shlobj.h>

#include <cstdint>
#include <string>
#include <vector>

namespace roxingma {
namespace config {
namespace {

constexpr wchar_t kSettingsKey[] = L"SOFTWARE\\RosXingMa\\Settings";
constexpr wchar_t kTablesRoot[] = L"SOFTWARE\\RosXingMa\\Tables";

std::wstring to_wide(const std::string& utf8) {
    if (utf8.empty()) return {};
    const int length = MultiByteToWideChar(CP_UTF8, 0, utf8.data(),
                                           static_cast<int>(utf8.size()),
                                           nullptr, 0);
    if (length <= 0) return {};
    std::wstring out(static_cast<std::size_t>(length), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8.data(),
                        static_cast<int>(utf8.size()), &out[0], length);
    return out;
}

std::string to_utf8(const std::wstring& wide) {
    if (wide.empty()) return {};
    const int length = WideCharToMultiByte(CP_UTF8, 0, wide.data(),
                                           static_cast<int>(wide.size()),
                                           nullptr, 0, nullptr, nullptr);
    if (length <= 0) return {};
    std::string out(static_cast<std::size_t>(length), '\0');
    WideCharToMultiByte(CP_UTF8, 0, wide.data(),
                        static_cast<int>(wide.size()), &out[0], length,
                        nullptr, nullptr);
    return out;
}

bool write_string(const std::wstring& key, const wchar_t* name,
                  const std::string& value) {
    HKEY handle = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, key.c_str(), 0, nullptr, 0,
                        KEY_SET_VALUE, nullptr, &handle, nullptr) !=
        ERROR_SUCCESS) {
        return false;
    }
    const std::wstring wide = to_wide(value);
    const DWORD bytes = static_cast<DWORD>((wide.size() + 1) * sizeof(wchar_t));
    const LSTATUS status = RegSetValueExW(
        handle, name, 0, REG_SZ, reinterpret_cast<const BYTE*>(wide.c_str()),
        bytes);
    RegCloseKey(handle);
    return status == ERROR_SUCCESS;
}

bool write_dword(const std::wstring& key, const wchar_t* name,
                 std::uint32_t value) {
    HKEY handle = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, key.c_str(), 0, nullptr, 0,
                        KEY_SET_VALUE, nullptr, &handle, nullptr) !=
        ERROR_SUCCESS) {
        return false;
    }
    const DWORD data = static_cast<DWORD>(value);
    const LSTATUS status = RegSetValueExW(
        handle, name, 0, REG_DWORD, reinterpret_cast<const BYTE*>(&data),
        sizeof(data));
    RegCloseKey(handle);
    return status == ERROR_SUCCESS;
}

bool read_string(const std::wstring& key, const wchar_t* name,
                 std::string& out) {
    HKEY handle = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, key.c_str(), 0, KEY_QUERY_VALUE,
                      &handle) != ERROR_SUCCESS) {
        return false;
    }
    DWORD size = 0;
    DWORD type = 0;
    LSTATUS status = RegQueryValueExW(handle, name, nullptr, &type, nullptr,
                                      &size);
    if (status != ERROR_SUCCESS || type != REG_SZ || size < sizeof(wchar_t) ||
        size > 64 * 1024) {
        RegCloseKey(handle);
        return false;
    }
    std::vector<wchar_t> buffer(size / sizeof(wchar_t) + 1, L'\0');
    status = RegQueryValueExW(handle, name, nullptr, &type,
                              reinterpret_cast<BYTE*>(buffer.data()), &size);
    RegCloseKey(handle);
    if (status != ERROR_SUCCESS || type != REG_SZ) return false;
    buffer.back() = L'\0';
    out = to_utf8(buffer.data());
    return true;
}

bool read_dword(const std::wstring& key, const wchar_t* name,
                std::uint32_t& out) {
    HKEY handle = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, key.c_str(), 0, KEY_QUERY_VALUE,
                      &handle) != ERROR_SUCCESS) {
        return false;
    }
    DWORD value = 0;
    DWORD type = 0;
    DWORD size = sizeof(value);
    const LSTATUS status = RegQueryValueExW(
        handle, name, nullptr, &type, reinterpret_cast<BYTE*>(&value), &size);
    RegCloseKey(handle);
    if (status != ERROR_SUCCESS || type != REG_DWORD ||
        size != sizeof(value)) {
        return false;
    }
    out = static_cast<std::uint32_t>(value);
    return true;
}

std::wstring table_key(const std::string& id) {
    return std::wstring(kTablesRoot) + L"\\" + to_wide(id);
}

}  // namespace

bool Win32TableStore::load_settings(UserSettings& out) const {
    out = UserSettings{};
    (void)read_string(kSettingsKey, L"ActiveTable", out.active_table);
    (void)read_dword(kSettingsKey, L"Revision", out.revision);
    (void)read_dword(kSettingsKey, L"SwitchMode", out.switch_mode);
    (void)read_dword(kSettingsKey, L"EmitRawOnNoMatch",
                     out.emit_raw_on_no_match);
    return true;
}

bool Win32TableStore::save_settings(const UserSettings& in) const {
    if (!write_string(kSettingsKey, L"ActiveTable", in.active_table)) {
        return false;
    }
    // Revision is published last: the IME's seqlock read treats a mismatch
    // between the two Revision reads as "writer in progress".
    if (!write_dword(kSettingsKey, L"SwitchMode", in.switch_mode) ||
        !write_dword(kSettingsKey, L"EmitRawOnNoMatch",
                     in.emit_raw_on_no_match)) {
        return false;
    }
    return write_dword(kSettingsKey, L"Revision", in.revision);
}

bool Win32TableStore::load_table(const std::string& id, TableRecord& out) const {
    if (!valid_table_id(id)) return false;
    const std::wstring key = table_key(id);
    out = TableRecord{};
    out.id = id;
    if (!read_string(key, L"Name", out.name) ||
        !read_string(key, L"Path", out.path)) {
        return false;
    }
    (void)read_string(key, L"Sha256", out.sha256);
    (void)read_dword(key, L"EntryCount", out.entry_count);
    (void)read_dword(key, L"CodeCount", out.code_count);
    (void)read_dword(key, L"MaxCodeLen", out.max_code_len);
    (void)read_dword(key, L"Order", out.order);
    (void)read_string(key, L"Alphabet", out.alphabet);
    (void)read_string(key, L"SourceKind", out.source_kind);
    (void)read_string(key, L"SourceFormat", out.source_format);
    (void)read_string(key, L"SourceName", out.source_name);
    (void)read_string(key, L"OriginPath", out.origin_path);
    (void)read_string(key, L"ImportedAt", out.imported_at);
    (void)read_string(key, L"License", out.license);
    (void)read_string(key, L"LicensePath", out.license_path);
    (void)read_string(key, L"UpstreamNotice", out.upstream_notice);
    return true;
}

bool Win32TableStore::save_table(const TableRecord& in) const {
    if (!valid_table_id(in.id)) return false;
    const std::wstring key = table_key(in.id);
    return write_string(key, L"Name", in.name) &&
           write_string(key, L"Path", in.path) &&
           write_string(key, L"Sha256", in.sha256) &&
           write_dword(key, L"EntryCount", in.entry_count) &&
           write_dword(key, L"CodeCount", in.code_count) &&
           write_dword(key, L"MaxCodeLen", in.max_code_len) &&
           write_string(key, L"Alphabet", in.alphabet) &&
           write_string(key, L"SourceKind", in.source_kind) &&
           write_string(key, L"SourceFormat", in.source_format) &&
           write_string(key, L"SourceName", in.source_name) &&
           write_string(key, L"OriginPath", in.origin_path) &&
           write_string(key, L"ImportedAt", in.imported_at) &&
           write_dword(key, L"Order", in.order) &&
           write_string(key, L"License", in.license) &&
           write_string(key, L"LicensePath", in.license_path) &&
           write_string(key, L"UpstreamNotice", in.upstream_notice);
}

bool Win32TableStore::remove_table(const std::string& id) const {
    if (!valid_table_id(id)) return false;
    const LSTATUS status = RegDeleteKeyW(HKEY_CURRENT_USER,
                                         table_key(id).c_str());
    return status == ERROR_SUCCESS || status == ERROR_FILE_NOT_FOUND;
}

std::vector<std::string> Win32TableStore::list_ids() const {
    std::vector<std::string> ids;
    HKEY handle = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kTablesRoot, 0,
                      KEY_ENUMERATE_SUB_KEYS, &handle) != ERROR_SUCCESS) {
        return ids;
    }
    for (DWORD index = 0;; ++index) {
        wchar_t name[256] = {};
        DWORD length = 255;
        if (RegEnumKeyExW(handle, index, name, &length, nullptr, nullptr,
                          nullptr, nullptr) != ERROR_SUCCESS) {
            break;
        }
        const std::string id = to_utf8(name);
        if (valid_table_id(id)) ids.push_back(id);
    }
    RegCloseKey(handle);
    return ids;
}

bool Win32TableStore::appdata_dir(std::string& out) const {
    wchar_t path[MAX_PATH + 1] = {};
    if (FAILED(SHGetFolderPathW(nullptr, CSIDL_APPDATA, nullptr, 0, path))) {
        return false;
    }
    out = to_utf8(std::wstring(path) + L"\\RosXingMa");
    return !out.empty();
}

}  // namespace config
}  // namespace roxingma
