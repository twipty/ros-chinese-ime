// RosPinyin - Simplified Chinese pinyin IME for ReactOS
// SPDX-License-Identifier: MIT
//
// M5 Win32 half of scheme-owned user data: two independent files in the same
// directory as the M4 dat files (<SystemDirectory>), never the registry
// (S0 decision). Mirrors dat_source_win.cpp's read discipline: size limits,
// full-read checks, and silent empty/default on every failure (AC4). These
// four symbols are strong here and shadow the weak stubs in dat_source.cpp.

#include <rospinyin/dat_source.hpp>

#include <windows.h>

#include <string>
#include <vector>

namespace rospinyin {
namespace {

constexpr wchar_t kLexiconFilename[] = L"rospinyin-user.dat";
constexpr wchar_t kConfigFilename[] = L"rospinyin-sentence.cfg";
// AC4: an oversized file is discarded before any allocation. Matches the
// UserLexicon blob cap so a corrupt file cannot grow memory without bound.
constexpr DWORD kMaxBlobBytes = 4u * 1024u * 1024u;

std::wstring user_data_path(const wchar_t* filename) {
    wchar_t system_dir[MAX_PATH] = {};
    const UINT length = GetSystemDirectoryW(system_dir, MAX_PATH);
    if (length == 0 || length >= MAX_PATH) return {};
    return std::wstring(system_dir) + L"\\" + filename;
}

// Returns true on a full read. `size == 0` is reported as success with an
// empty blob so callers apply their own default (empty lexicon / switch on).
bool read_blob(const wchar_t* filename, std::string& blob) {
    blob.clear();
    const std::wstring path = user_data_path(filename);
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

bool write_blob(const wchar_t* filename, const std::string& blob) {
    if (blob.size() > kMaxBlobBytes) return false;
    const std::wstring path = user_data_path(filename);
    if (path.empty()) return false;

    // P2-1: never OPEN the live file for writing. Write a sibling temp file,
    // flush it, then atomically replace the target. A crash/power loss while
    // writing leaves the previous (valid) blob intact instead of a truncated
    // one that load_user_lexicon()/read_blob() would silently discard.
    const std::wstring temp_path = user_data_temp_path(path);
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

}  // namespace

std::string load_user_lexicon() {
    std::string blob;
    return read_blob(kLexiconFilename, blob) ? blob : std::string();
}

bool save_user_lexicon(const std::string& blob) {
    return write_blob(kLexiconFilename, blob);
}

bool load_sentence_enabled() {
    std::string blob;
    // Missing / empty / unreadable all mean "default ON" (S0 default).
    if (!read_blob(kConfigFilename, blob) || blob.empty()) return true;
    return blob == "1";
}

bool save_sentence_enabled(bool enabled) {
    return write_blob(kConfigFilename, enabled ? "1" : "0");
}

}  // namespace rospinyin
