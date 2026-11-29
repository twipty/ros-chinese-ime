// RosXingMa - shape-code IME for ReactOS
// SPDX-License-Identifier: MIT
//
// Windows-only half of the shape data layer. Read-only: every write belongs
// to the P4 configuration tool / data-pack installer.

#include <roxingma/table_source_win.hpp>

#include <windows.h>

#include <cstdint>
#include <string>
#include <vector>

namespace roxingma {
namespace {

constexpr wchar_t kSettingsKey[] = L"SOFTWARE\\RosXingMa\\Settings";
constexpr wchar_t kTablesRoot[] = L"SOFTWARE\\RosXingMa\\Tables\\";

bool read_dword(const std::wstring& key, const wchar_t* name,
                std::uint32_t& out) {
    HKEY handle = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, key.c_str(), 0, KEY_READ,
                      &handle) != ERROR_SUCCESS) {
        return false;
    }
    DWORD value = 0;
    DWORD type = 0;
    DWORD size = sizeof(value);
    const LSTATUS status = RegQueryValueExW(
        handle, name, nullptr, &type,
        reinterpret_cast<BYTE*>(&value), &size);
    RegCloseKey(handle);
    if (status != ERROR_SUCCESS || type != REG_DWORD || size != sizeof(value)) {
        return false;
    }
    out = static_cast<std::uint32_t>(value);
    return true;
}

bool read_string(const std::wstring& key, const wchar_t* name,
                 std::wstring& out) {
    HKEY handle = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, key.c_str(), 0, KEY_READ,
                      &handle) != ERROR_SUCCESS) {
        return false;
    }
    DWORD size = 0;
    LSTATUS status = RegQueryValueExW(handle, name, nullptr, nullptr,
                                      nullptr, &size);
    if (status != ERROR_SUCCESS || size < sizeof(wchar_t) ||
        size > 64 * 1024) {
        RegCloseKey(handle);
        return false;
    }
    std::vector<wchar_t> buffer(size / sizeof(wchar_t) + 1, L'\0');
    DWORD type = 0;
    status = RegQueryValueExW(handle, name, nullptr, &type,
                              reinterpret_cast<BYTE*>(buffer.data()), &size);
    RegCloseKey(handle);
    if (status != ERROR_SUCCESS || type != REG_SZ) return false;
    buffer.back() = L'\0';
    out.assign(buffer.data());
    return true;
}

std::string to_utf8(const std::wstring& wide) {
    const int length = WideCharToMultiByte(CP_UTF8, 0, wide.c_str(), -1,
                                           nullptr, 0, nullptr, nullptr);
    if (length <= 1) return {};
    std::string out(static_cast<std::size_t>(length - 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, wide.c_str(), -1, &out[0], length,
                        nullptr, nullptr);
    return out;
}

bool valid_id(const std::string& id) {
    if (id.empty() || id.size() > 32) return false;
    const auto alpha = [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9');
    };
    if (!alpha(id[0])) return false;
    for (const char c : id) {
        if (!alpha(c) && c != '_' && c != '-') return false;
    }
    return true;
}

bool query_once(TableDescriptor& out) {
    std::uint32_t revision = 0;
    if (!read_dword(kSettingsKey, L"Revision", revision)) return false;

    std::wstring id_wide;
    if (!read_string(kSettingsKey, L"ActiveTable", id_wide)) return false;
    if (id_wide.empty()) {
        out = TableDescriptor{};  // empty id is a valid "no active table"
        return true;
    }

    const std::string id = to_utf8(id_wide);
    if (!valid_id(id)) return false;

    std::wstring path_wide;
    if (!read_string(std::wstring(kTablesRoot) + id_wide, L"Path",
                     path_wide)) {
        return false;
    }
    const std::string path = to_utf8(path_wide);
    if (path.empty()) return false;

    std::uint32_t revision_again = 0;
    if (!read_dword(kSettingsKey, L"Revision", revision_again) ||
        revision != revision_again) {
        return false;  // writer in progress; retry
    }

    out.id = id;
    out.path = path;
    out.revision = revision;
    return true;
}

}  // namespace

bool Win32TableSource::current(TableDescriptor& out) const {
    for (int attempt = 0; attempt < 2; ++attempt) {
        if (query_once(out)) {
            if (!out.id.empty()) {
                last_good_ = out;
                has_last_good_ = true;
            } else {
                has_last_good_ = false;
            }
            return true;
        }
    }
    // Two inconsistent reads: do not adopt a half-written descriptor. Replay
    // the last one so ShapeStore reports "no change" instead of dropping the
    // active table.
    if (has_last_good_) {
        out = last_good_;
        return true;
    }
    return false;
}

bool win32_dat_reader(const std::string& path, std::string& bytes) {
    int wide_length = MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1,
                                          nullptr, 0);
    if (wide_length <= 1) return false;
    std::wstring wide(static_cast<std::size_t>(wide_length), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, &wide[0], wide_length);

    HANDLE handle = CreateFileW(wide.c_str(), GENERIC_READ, FILE_SHARE_READ,
                                nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL,
                                nullptr);
    if (handle == INVALID_HANDLE_VALUE) return false;

    LARGE_INTEGER file_size{};
    if (!GetFileSizeEx(handle, &file_size) || file_size.QuadPart < 0 ||
        file_size.QuadPart > 0x7FFFFFFFLL) {
        CloseHandle(handle);
        return false;
    }

    std::string buffer(static_cast<std::size_t>(file_size.QuadPart), '\0');
    bool ok = true;
    if (!buffer.empty()) {
        DWORD read = 0;
        ok = ReadFile(handle, &buffer[0], static_cast<DWORD>(buffer.size()),
                      &read, nullptr) != FALSE &&
             read == buffer.size();
    }
    CloseHandle(handle);
    if (!ok) return false;
    bytes = std::move(buffer);
    return true;
}

}  // namespace roxingma
