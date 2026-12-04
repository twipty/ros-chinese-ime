// RosPinyin - Simplified Chinese pinyin IME for ReactOS
// SPDX-License-Identifier: MIT
//
// M6 Win32 half of the unified settings store: one file in the same directory
// as the M4 dat / M5 user data (<SystemDirectory>), never the registry (S0
// decision). Mirrors user_data_win.cpp's read discipline and reuses the same
// temp-file + MoveFileExW atomic replacement so a crash mid-write cannot leave
// a truncated settings blob that would silently reset the user's choices.
// Only the two blob-level functions are defined strongly here; they shadow the
// weak stubs in src/settings_store.cpp under ROSPINYIN_REQUIRE_SYSTEM_TABLE.
// The orchestration layer (load_settings/save_settings), the pure string helper
// (settings_temp_path) and clear_settings_for_test live ONLY in that stub:
// load_settings() calls the strong blob reader here, exactly like
// dat_source.cpp's load_pinyin_table() calls load_system_table(). Defining the
// orchestration in both TUs produced a multiple-definition link error.

#include <rospinyin/settings_store.hpp>

#include <windows.h>

#include <string>
#include <vector>

namespace rospinyin {
namespace {

constexpr wchar_t kSettingsFilename[] = L"rospinyin-settings.dat";
constexpr DWORD kMaxBlobBytes = 4u * 1024u * 1024u;

std::wstring settings_path() {
    wchar_t system_dir[MAX_PATH] = {};
    const UINT length = GetSystemDirectoryW(system_dir, MAX_PATH);
    if (length == 0 || length >= MAX_PATH) return {};
    return std::wstring(system_dir) + L"\\" + kSettingsFilename;
}

bool read_blob(std::string& blob) {
    blob.clear();
    const std::wstring path = settings_path();
    if (path.empty()) return false;
    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ,
                              nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL,
                              nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    const DWORD size = GetFileSize(file, nullptr);
    if (size == INVALID_FILE_SIZE || size > kMaxBlobBytes) {
        CloseHandle(file);
        return false;
    }
    if (size == 0) {
        CloseHandle(file);
        return true;
    }
    std::vector<char> bytes(size);
    DWORD read = 0;
    const BOOL ok = ReadFile(file, bytes.data(), size, &read, nullptr);
    CloseHandle(file);
    if (!ok || read != size) return false;
    blob.assign(bytes.data(), bytes.size());
    return true;
}

}  // namespace

std::string load_settings_blob() {
    std::string blob;
    return read_blob(blob) ? blob : std::string();
}

bool save_settings_blob(const std::string& blob) {
    if (blob.size() > kMaxBlobBytes) return false;
    const std::wstring path = settings_path();
    if (path.empty()) return false;
    const std::wstring temp_path = settings_temp_path(path);

    HANDLE file = CreateFileW(temp_path.c_str(), GENERIC_WRITE, 0, nullptr,
                              CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;

    DWORD written = 0;
    BOOL ok = blob.empty()
                  ? TRUE
                  : WriteFile(file, blob.data(),
                              static_cast<DWORD>(blob.size()), &written,
                              nullptr);
    if (ok && !blob.empty() && written != blob.size()) ok = FALSE;
    if (ok && !FlushFileBuffers(file)) ok = FALSE;
    CloseHandle(file);
    if (!ok) {
        DeleteFileW(temp_path.c_str());
        return false;
    }
    if (!MoveFileExW(temp_path.c_str(), path.c_str(),
                     MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        DeleteFileW(temp_path.c_str());
        return false;
    }
    return true;
}

}  // namespace rospinyin
