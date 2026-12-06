// RosXingMa - shape-code IME for ReactOS
// SPDX-License-Identifier: MIT
// See LICENSE and NOTICE.txt at the repository root.
//
// Win32 half of the rubus settings store: one file in the platform's system
// data directory, never the registry. The path comes from imfw::Port so a
// second frontend only needs a different port() to reuse this policy. The
// temp file + MoveFileExW replacement keeps a crash mid-write from silently
// resetting every user preference. Only the two blob functions live here;
// serialize/deserialize stay in src/settings_store.cpp in both builds.

#include <roxingma/settings_store.hpp>

#include <imfw/port.hpp>

#include <windows.h>

#include <string>
#include <vector>

namespace roxingma {
namespace {

constexpr wchar_t kSettingsFilename[] = L"roxingma-settings.dat";
constexpr DWORD kMaxBlobBytes = 4u * 1024u * 1024u;

std::wstring widen_utf8(const std::string& text) {
    if (text.empty()) return {};
    const int wide_len = MultiByteToWideChar(
        CP_UTF8, 0, text.c_str(), static_cast<int>(text.size()), nullptr, 0);
    if (wide_len <= 0) return {};
    std::wstring out(static_cast<std::size_t>(wide_len), L'\0');
    if (MultiByteToWideChar(CP_UTF8, 0, text.c_str(),
                            static_cast<int>(text.size()), out.data(),
                            wide_len) != wide_len) {
        return {};
    }
    return out;
}

std::wstring settings_path() {
    const std::string dir = imfw::port().system_data_dir();
    if (dir.empty()) return {};
    return widen_utf8(dir) + L"\\" + kSettingsFilename;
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
    if (ok == FALSE || read != size) return false;
    blob.assign(bytes.data(), bytes.size());
    return true;
}

bool write_blob(const std::string& blob) {
    if (blob.size() > kMaxBlobBytes) return false;
    const std::wstring path = settings_path();
    if (path.empty()) return false;
    const std::wstring temp = settings_temp_path(path);
    HANDLE file = CreateFileW(temp.c_str(), GENERIC_WRITE, 0, nullptr,
                              CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    DWORD written = 0;
    BOOL ok = TRUE;
    if (!blob.empty()) {
        ok = WriteFile(file, blob.data(), static_cast<DWORD>(blob.size()),
                       &written, nullptr);
    }
    if (ok == FALSE || written != blob.size()) {
        CloseHandle(file);
        DeleteFileW(temp.c_str());
        return false;
    }
    if (FlushFileBuffers(file) == FALSE) {
        CloseHandle(file);
        DeleteFileW(temp.c_str());
        return false;
    }
    CloseHandle(file);
    return MoveFileExW(temp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING) !=
           FALSE;
}

}  // namespace

std::string load_settings_blob() {
    std::string blob;
    (void)read_blob(blob);  // missing/corrupt => empty => Settings defaults
    return blob;
}

bool save_settings_blob(const std::string& blob) { return write_blob(blob); }

}  // namespace roxingma
