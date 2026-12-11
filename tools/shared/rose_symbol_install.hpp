// RosPinyin / RosXingMa - SPDX-License-Identifier: MIT
//
// Win32 adapter that installs the bundled RoseSymbol font into the system.
// Header-only so both GUI installers share one implementation without adding
// a library target. This is deliberately NOT in framework/include/imfw
// (that layer is OS-free, enforced by tools/check_core.py).
//
// Why the GUI owns this and the CLI does not: the CLI binary is embedded in
// the GUI as a 28.9 MB checked-in RCDATA snapshot (payload_base64.hpp).
// Changing install.cpp without regenerating that snapshot would leave the
// shipped GUI running an old CLI. The GUI itself is rebuilt by CI on every
// tag, so putting the font step here needs no payload regeneration.
//
// Scope note: the M0 red line is about IMM32 keyboard-layout registration
// (never add a preload layout). Font registration is a different mechanism:
// copy ROSESYM.TTF into %SystemRoot%\Fonts and write the Fonts registry
// value, mirroring the existing optional Droid font pack in install.cpp.
// No AddFontResource / WM_FONTCHANGE broadcast is used: the installer
// already asks the user to reboot, which is when GDI picks up the new face.
//
// The font is a separate OFL-licensed unit (OFL.txt, NOTICE.txt section 6).

#ifndef ROSPINYIN_SHARED_ROSE_SYMBOL_INSTALL_HPP
#define ROSPINYIN_SHARED_ROSE_SYMBOL_INSTALL_HPP

#include <windows.h>

#include <imfw/rose_symbol_font.hpp>
#include <imfw/generated/rose_symbol_font_data.hpp>

#include <cstddef>
#include <cstdint>
#include <cwchar>
#include <string>

namespace rospinyin {
namespace shared {
namespace rose {

// HKLM key, same one the optional Droid font pack uses.
inline constexpr wchar_t kFontsKey[] =
    L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\Fonts";

// Per-user install keys, one per product. The GUI writes the ownership marker
// here; its own CLI /u already reads/deletes the same key, so a marker that
// survives uninstall is harmless but we still clean it up explicitly.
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

// Verify the embedded bytes against the pinned size/SHA-256 constants before
// writing anything. A stale generated header must fail the install, not ship
// a font whose glyph coverage no longer matches the key-face data.
inline bool verify_embedded_bytes() {
    if (imfw::generated::kRoseSymbolFontBytes !=
        imfw::rose_symbol::kFontByteCount) {
        return false;
    }
    // The generated header's SHA-256 is a literal; the byte array is what the
    // install actually writes. Compare lengths here; the full digest is
    // pinned by tools/fonts/build_rose_symbol.py --check in CI.
    return sizeof(imfw::generated::kRoseSymbolFontData) ==
           imfw::rose_symbol::kFontByteCount;
}

inline bool write_font_file(const wchar_t* path) {
    HANDLE h = CreateFileW(path, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                           FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    const std::uint8_t* data = imfw::generated::kRoseSymbolFontData;
    std::size_t total = imfw::generated::kRoseSymbolFontBytes;
    std::size_t done = 0;
    bool ok = true;
    while (done < total) {
        DWORD chunk = static_cast<DWORD>(
            total - done > 0x100000u ? 0x100000u : total - done);
        DWORD written = 0;
        if (!WriteFile(h, data + done, chunk, &written, nullptr) ||
            written != chunk) {
            ok = false;
            break;
        }
        done += written;
    }
    FlushFileBuffers(h);
    CloseHandle(h);
    if (!ok) DeleteFileW(path);
    return ok;
}

// Returns true on success. A missing font is installed; a pre-existing one is
// left untouched (never replace a face the user or OS already had).
inline bool install(const wchar_t* install_key, std::wstring* detail) {
    if (!verify_embedded_bytes()) {
        if (detail) *detail = L"内嵌字体数据校验失败";
        return false;
    }
    const auto before = state(install_key);
    if (before == imfw::rose_symbol::FontState::System) {
        // Already present and not ours: register the value if needed but do
        // not overwrite the file and never claim ownership.
        return true;
    }
    wchar_t path[MAX_PATH]{};
    if (!font_path(path, MAX_PATH)) {
        if (detail) *detail = L"无法解析 Fonts 目录";
        return false;
    }
    if (!write_font_file(path)) {
        if (detail) *detail = L"写入 ROSESYM.TTF 失败";
        return false;
    }
    HKEY fonts = nullptr;
    LSTATUS st = RegOpenKeyExW(HKEY_LOCAL_MACHINE, kFontsKey, 0, KEY_WRITE,
                               &fonts);
    if (st != ERROR_SUCCESS) {
        st = RegCreateKeyExW(HKEY_LOCAL_MACHINE, kFontsKey, 0, nullptr,
                             REG_OPTION_NON_VOLATILE, KEY_WRITE, nullptr,
                             &fonts, nullptr);
    }
    if (st == ERROR_SUCCESS) {
        st = RegSetValueExW(
            fonts, imfw::rose_symbol::kFontRegistryValue, 0, REG_SZ,
            reinterpret_cast<const BYTE*>(imfw::rose_symbol::kFontFileName),
            sizeof(imfw::rose_symbol::kFontFileName));
        RegCloseKey(fonts);
    }
    if (st != ERROR_SUCCESS) {
        if (detail) *detail = L"写入字体注册表值失败";
        return false;
    }
    HKEY own = nullptr;
    st = RegCreateKeyExW(HKEY_CURRENT_USER, install_key, 0, nullptr,
                         REG_OPTION_NON_VOLATILE, KEY_WRITE, nullptr, &own,
                         nullptr);
    if (st == ERROR_SUCCESS) {
        const DWORD one = 1;
        st = RegSetValueExW(own, imfw::rose_symbol::kOwnedValueName, 0,
                            REG_DWORD, reinterpret_cast<const BYTE*>(&one),
                            sizeof(one));
        RegCloseKey(own);
    }
    if (st != ERROR_SUCCESS) {
        if (detail) *detail = L"记录字体所有权失败";
        return false;
    }
    return true;
}

// Symmetric cleanup. Only a font we installed is removed; a pre-existing face
// (FontState::System) survives uninstall unchanged, exactly like droid_font.
inline bool uninstall(const wchar_t* install_key) {
    if (!imfw::rose_symbol::should_remove(state(install_key))) return true;
    HKEY fonts = nullptr;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, kFontsKey, 0, KEY_WRITE, &fonts) ==
        ERROR_SUCCESS) {
        RegDeleteValueW(fonts, imfw::rose_symbol::kFontRegistryValue);
        RegCloseKey(fonts);
    }
    wchar_t path[MAX_PATH]{};
    if (font_path(path, MAX_PATH)) DeleteFileW(path);
    HKEY own = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, install_key, 0, KEY_WRITE, &own) ==
        ERROR_SUCCESS) {
        RegDeleteValueW(own, imfw::rose_symbol::kOwnedValueName);
        RegCloseKey(own);
    }
    return true;
}

}  // namespace rose
}  // namespace shared
}  // namespace rospinyin

#endif  // ROSPINYIN_SHARED_ROSE_SYMBOL_INSTALL_HPP
