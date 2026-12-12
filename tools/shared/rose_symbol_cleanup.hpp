// RosPinyin / RosXingMa - SPDX-License-Identifier: MIT
//
// Win32 adapter for RoseSymbol *removal* only. Split out of
// rose_symbol_install.hpp so the command-line installers can clean up the
// font without pulling the 221 KB embedded font bitmap into their binaries:
// uninstall needs the metadata (file name, registry value, ownership marker),
// never the glyph bytes.
//
// DEF-011 (2026-12-12) — why this file takes an explicit `owned_snapshot`:
//
//   The ownership marker lives in HKCU\SOFTWARE\RosPinyin\Install (and
//   HKCU\SOFTWARE\RosXingMa for the other product). The CLI's own uninstall
//   deletes exactly that key. The old flow ran the CLI first and asked
//   state() afterwards, so the marker was already gone, the font was
//   classified as a pre-existing System face, and cleanup was silently
//   skipped — leaving ROSESYM.TTF and its HKLM value behind forever.
//
//   Callers MUST therefore read owned() *before* deleting the install key and
//   pass that snapshot here. A deferred delete (font still mapped by GDI) is
//   reported as CleanupOutcome::DeferredToReboot and completed on next boot
//   via MOVEFILE_DELAY_UNTIL_REBOOT.

#ifndef ROSPINYIN_SHARED_ROSE_SYMBOL_CLEANUP_HPP
#define ROSPINYIN_SHARED_ROSE_SYMBOL_CLEANUP_HPP

#include <windows.h>

#include <imfw/rose_symbol_font.hpp>

#include <cstddef>
#include <cwchar>
#include <string>

namespace rospinyin {
namespace shared {
namespace rose {

// HKLM key, same one the optional Droid font pack uses.
inline constexpr wchar_t kFontsKey[] =
    L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\Fonts";

// Per-user install keys, one per product. The GUI writes the ownership marker
// here; the CLI's /u deletes this same key, which is why the marker must be
// sampled before that happens.
inline constexpr wchar_t kPinyinInstallKey[] = L"SOFTWARE\\RosPinyin\\Install";
inline constexpr wchar_t kXingmaInstallKey[] = L"SOFTWARE\\RosXingMa";

inline bool font_path(wchar_t* out, std::size_t cch) {
    UINT n = GetWindowsDirectoryW(out, static_cast<UINT>(cch));
    if (n == 0 || n >= cch) return false;
    static constexpr wchar_t suffix[] = L"\\Fonts\\";
    if (std::wcslen(out) + std::wcslen(suffix) +
            std::wcslen(imfw::rose_symbol::kFontFileName) >= cch) {
        return false;
    }
    std::wcscat(out, suffix);
    std::wcscat(out, imfw::rose_symbol::kFontFileName);
    return true;
}

inline bool font_present() {
    wchar_t path[MAX_PATH]{};
    return font_path(path, MAX_PATH) &&
           GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES;
}

inline bool owned(const wchar_t* install_key) {
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, install_key, 0, KEY_READ, &key) !=
        ERROR_SUCCESS) {
        return false;
    }
    DWORD value = 0, type = 0, size = sizeof(value);
    const bool ok =
        RegQueryValueExW(key, imfw::rose_symbol::kOwnedValueName, nullptr,
                         &type, reinterpret_cast<BYTE*>(&value), &size) ==
            ERROR_SUCCESS &&
        type == REG_DWORD && value == 1;
    RegCloseKey(key);
    return ok;
}

inline imfw::rose_symbol::FontState state(const wchar_t* install_key) {
    if (!font_present()) return imfw::rose_symbol::FontState::Missing;
    return owned(install_key) ? imfw::rose_symbol::FontState::Owned
                              : imfw::rose_symbol::FontState::System;
}

namespace cleanup_detail {

// Remove one registry value. ERROR_FILE_NOT_FOUND / ERROR_PATH_NOT_FOUND mean
// the end state is already correct, so they count as success.
inline bool delete_value(HKEY root, const wchar_t* key, const wchar_t* value,
                         std::wstring* detail, const wchar_t* what) {
    HKEY handle = nullptr;
    if (RegOpenKeyExW(root, key, 0, KEY_WRITE, &handle) != ERROR_SUCCESS) {
        return true;  // key already gone: nothing left to delete
    }
    const LSTATUS st = RegDeleteValueW(handle, value);
    RegCloseKey(handle);
    if (st == ERROR_SUCCESS || st == ERROR_FILE_NOT_FOUND ||
        st == ERROR_PATH_NOT_FOUND) {
        return true;
    }
    if (detail) *detail = what;
    return false;
}

// Delete the font file, degrading to a reboot-time deletion when GDI still
// holds it open. Never report InUse unless the deferral was actually queued.
inline imfw::rose_symbol::FileDeleteOutcome delete_font_file(
    const wchar_t* path, std::wstring* detail) {
    if (DeleteFileW(path)) {
        return imfw::rose_symbol::FileDeleteOutcome::Deleted;
    }
    const DWORD error = GetLastError();
    if (error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND) {
        return imfw::rose_symbol::FileDeleteOutcome::Absent;
    }
    if (error == ERROR_SHARING_VIOLATION || error == ERROR_ACCESS_DENIED) {
        if (MoveFileExW(path, nullptr, MOVEFILE_DELAY_UNTIL_REBOOT)) {
            return imfw::rose_symbol::FileDeleteOutcome::InUse;
        }
        if (detail) *detail = L"字体文件被占用，且无法登记重启删除";
        return imfw::rose_symbol::FileDeleteOutcome::Failed;
    }
    if (detail) *detail = L"删除 ROSESYM.TTF 失败";
    return imfw::rose_symbol::FileDeleteOutcome::Failed;
}

}  // namespace cleanup_detail

// Symmetric cleanup. `owned_snapshot` MUST come from owned() taken before the
// install key was deleted (see the file header); `install_key` names the
// product's HKCU key so the ownership marker is cleared from the right place.
// A pre-existing face is never touched: false short-circuits to Cleaned
// without any file system access.
inline imfw::rose_symbol::CleanupOutcome uninstall(bool owned_snapshot,
                                                   const wchar_t* install_key,
                                                   std::wstring* detail) {
    using imfw::rose_symbol::CleanupOutcome;
    using imfw::rose_symbol::FileDeleteOutcome;
    if (!owned_snapshot) return CleanupOutcome::Cleaned;

    bool registry_ok = cleanup_detail::delete_value(
        HKEY_LOCAL_MACHINE, kFontsKey, imfw::rose_symbol::kFontRegistryValue,
        detail, L"删除字体注册表值失败");

    wchar_t path[MAX_PATH]{};
    FileDeleteOutcome file = FileDeleteOutcome::Absent;
    if (font_path(path, MAX_PATH)) {
        file = cleanup_detail::delete_font_file(path, detail);
    }

    // The install key is usually already gone (the CLI deleted it); tolerating
    // that keeps this idempotent for callers that run before/after the CLI.
    registry_ok = cleanup_detail::delete_value(
                      HKEY_CURRENT_USER, install_key,
                      imfw::rose_symbol::kOwnedValueName, detail,
                      L"清除字体所有权标记失败") &&
                  registry_ok;

    if (!registry_ok || file == FileDeleteOutcome::Failed) {
        return CleanupOutcome::Failed;
    }
    return imfw::rose_symbol::needs_reboot_delete(file)
               ? CleanupOutcome::DeferredToReboot
               : CleanupOutcome::Cleaned;
}

// Compatibility wrapper for callers that have not sampled ownership yet (for
// example a future CLI that cleans the font before touching its own keys).
// GUI and CLI uninstall paths must use the snapshot overload instead.
inline imfw::rose_symbol::CleanupOutcome uninstall(const wchar_t* install_key,
                                                   std::wstring* detail) {
    return uninstall(owned(install_key), install_key, detail);
}

}  // namespace rose
}  // namespace shared
}  // namespace rospinyin

#endif  // ROSPINYIN_SHARED_ROSE_SYMBOL_CLEANUP_HPP
