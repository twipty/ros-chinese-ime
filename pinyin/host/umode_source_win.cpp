// RosPinyin - Simplified Chinese pinyin IME for ReactOS
// SPDX-License-Identifier: MIT
//
// Win32 half of the lazy U-mode data source: read
// <SystemDirectory>\rospinyin-umode.dat, verify size + SHA-256 pin, then
// parse through the platform-independent UModeIndex. A missing, truncated or
// mismatched file returns nullptr so U-mode silently disables itself with
// zero impact on ordinary pinyin input.

#include <rospinyin/umode_index.hpp>

#include <tools/umode/umode_guard.hpp>

#include <windows.h>

#include <string>
#include <vector>

namespace rospinyin::umode {

std::shared_ptr<const UModeIndex> load_umode_index() {
    wchar_t system_dir[MAX_PATH] = {};
    const UINT length = GetSystemDirectoryW(system_dir, MAX_PATH);
    if (length == 0 || length >= MAX_PATH) return nullptr;
    const std::wstring path =
        std::wstring(system_dir) + L"\\rospinyin-umode.dat";
    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ,
                              nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL,
                              nullptr);
    if (file == INVALID_HANDLE_VALUE) return nullptr;
    const DWORD size = GetFileSize(file, nullptr);
    if (size != kUmodeSize) {
        CloseHandle(file);
        return nullptr;
    }
    std::string bytes(static_cast<std::size_t>(size), '\0');
    DWORD read = 0;
    const BOOL ok = ReadFile(file, bytes.data(), size, &read, nullptr);
    CloseHandle(file);
    if (!ok || read != size) return nullptr;
    if (!UModeIndex::verify_guard(bytes)) return nullptr;
    return UModeIndex::parse(std::move(bytes));
}

}  // namespace rospinyin::umode
