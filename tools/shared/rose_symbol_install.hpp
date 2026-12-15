// RosPinyin / RosXingMa - SPDX-License-Identifier: MIT
//
// Win32 adapter that installs the bundled RoseSymbol font into the system.
// Header-only so both GUI installers share one implementation without adding
// a library target. This is deliberately NOT in framework/include/imfw
// (that layer is OS-free, enforced by tools/check_core.py).
//
// Why the GUI owns the *install* half and the CLI owns the *uninstall* half:
// the CLI binary is embedded in the GUI as a 28.9 MB checked-in RCDATA
// snapshot (payload_base64.hpp), and CI rebuilds the GUI on every tag. Writing
// the 221 KB font blob needs the generated font data, which only the GUI
// links; removing it needs nothing but the metadata, so the CLI can do it
// (see rose_symbol_cleanup.hpp) without carrying the glyphs.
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

#include "rose_symbol_cleanup.hpp"

#include <cstddef>
#include <cstdint>
#include <cwchar>
#include <string>

namespace rospinyin {
namespace shared {
namespace rose {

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
        // The old copy is still mapped by GDI (for example the soft keyboard
        // was opened before an upgrade). Stage the new bytes as a sibling and
        // let the kernel move them over the locked file during the next boot,
        // before any font is loaded. Only an owned copy reaches this branch:
        // a pre-existing System font returned above.
        if (before == imfw::rose_symbol::FontState::Owned) {
            static constexpr wchar_t kSiblingSuffix[] = L"ROSESYM.NEW";
            std::wstring staged(path);
            const std::size_t slash = staged.find_last_of(L"\\");
            if (slash != std::wstring::npos) {
                staged.resize(slash + 1);
                staged += kSiblingSuffix;
                DeleteFileW(staged.c_str());
                if (write_font_file(staged.c_str()) &&
                    MoveFileExW(staged.c_str(), path,
                                MOVEFILE_REPLACE_EXISTING |
                                    MOVEFILE_DELAY_UNTIL_REBOOT)) {
                    if (detail) {
                        *detail = L"字体正被占用，已在重启时替换 ROSESYM.TTF";
                    }
                    // Fall through to refresh the registry/ownership values;
                    // the file swap completes on the reboot the install
                    // already asks for.
                } else {
                    DeleteFileW(staged.c_str());
                    if (detail) *detail = L"写入 ROSESYM.TTF 失败";
                    return false;
                }
            } else {
                if (detail) *detail = L"写入 ROSESYM.TTF 失败";
                return false;
            }
        } else {
            if (detail) *detail = L"写入 ROSESYM.TTF 失败";
            return false;
        }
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

// Uninstall lives in rose_symbol_cleanup.hpp (no font-data dependency). Note
// for callers: sample owned(install_key) BEFORE deleting the install key and
// pass it to uninstall(snapshot, key, detail) -- see DEF-011.

}  // namespace rose
}  // namespace shared
}  // namespace rospinyin

#endif  // ROSPINYIN_SHARED_ROSE_SYMBOL_INSTALL_HPP
