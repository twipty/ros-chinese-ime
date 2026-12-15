// RosPinyin / RosXingMa - SPDX-License-Identifier: MIT
//
// RoseSymbol font distribution metadata. Pure C++, no Win32: both installers
// and the host-side tests use the same names, checksum and ownership rules.
//
// RoseSymbol is a 216 KB subset merged from 13 SIL OFL 1.1 Noto fonts. It
// covers all 1168 code points used by the soft-keyboard key faces. Shipping
// it with the installer is what makes those faces visible on a real user's
// machine; without it GDI falls back to a face with no Runic / music / card /
// mahjong / IPA glyphs and the keys render blank.
//
// The font is a SEPARATE OFL-licensed distribution unit, never part of the
// MIT code unit. See OFL.txt and NOTICE.txt section 6.
//
// Byte data lives in framework/generated/rose_symbol_font_data.hpp, generated
// by tools/fonts/build_rose_symbol.py. This header intentionally does NOT
// include it: host tests only need the metadata, and including 221 KB of
// constants into every test TU would be wasteful.

#pragma once

#include <cstddef>
#include <string_view>

namespace imfw {
namespace rose_symbol {

// 8.3-safe file name inside %SystemRoot%\Fonts. Kept short so the registry
// value and the file name agree on every ReactOS build.
inline constexpr wchar_t kFontFileName[] = L"ROSESYM.TTF";

// Value under HKLM\SOFTWARE\Microsoft\Windows NT\CurrentVersion\Fonts.
inline constexpr wchar_t kFontRegistryValue[] = L"RoseSymbol (TrueType)";

// Ownership marker in the per-user install key. Only a font we installed is
// removed by /u; a pre-existing ROSESYM.TTF is left untouched.
inline constexpr wchar_t kOwnedValueName[] = L"RoseSymbolFontOwned";

// Human-facing family name; must match the font's internal name exactly, or
// CreateFontIfResolved() (GetTextFaceW check) will reject it.
inline constexpr wchar_t kFontFamilyName[] = L"RoseSymbol";

// 2026-12-15 vertical-metrics remediation (see build_rose_symbol.py): the
// legacy U6 merge pinned SHA bbb6c119...21618 drew every glyph at ~1/3 size
// under GDI positive lfHeight (winAscent+winDescent was 3105+2550).
inline constexpr std::size_t kFontByteCount = 221504;
inline constexpr const char* kFontSha256 =
    "3c5047061e82dfceb0c6f6a7822bcc1495944c11cf8d5b82e0a22bb462041756";

// OFL attribution: the merged font is a Modified Version. Its family name
// contains no Reserved Font Name ('Source'), so renaming is permitted.
inline constexpr const char* kLicenseFile[] = {"OFL.txt"};

enum class FontState : int {
    Missing = 0,   // no ROSESYM.TTF in the Fonts directory
    System = 1,    // present before us: never replaced, never removed
    Owned = 2,     // installed by this package: /u cleans it up
};

// Symmetric cleanup: only our own copy is removed on uninstall.
inline constexpr bool should_remove(FontState state) noexcept {
    return state == FontState::Owned;
}

// DEF-011 (2026-12-12): how a delete of ROSESYM.TTF actually ended.
//
// The font file may still be mapped by GDI after a reboot, so DeleteFileW can
// fail with a sharing violation. That is not a failure of the uninstall: the
// file is scheduled for removal on the next boot instead. Keeping the outcome
// explicit is what lets the adapter tell "postponed" apart from "broken", and
// what keeps the check host-testable (no Win32 error codes here).
enum class FileDeleteOutcome : int {
    Deleted = 0,  // DeleteFileW succeeded
    Absent = 1,   // nothing to delete; the end state is already correct
    InUse = 2,    // sharing/access violation: registered for deletion at reboot
    Failed = 3,   // any other error: needs to be reported, not hidden
};

inline constexpr bool needs_reboot_delete(FileDeleteOutcome outcome) noexcept {
    return outcome == FileDeleteOutcome::InUse;
}

// Aggregate result of the whole cleanup (registry value + file + marker).
enum class CleanupOutcome : int {
    Cleaned = 0,           // everything we owned is gone
    DeferredToReboot = 1,  // file removal queued; reboot completes the job
    Failed = 2,            // something went wrong and must be surfaced
};

// A deferred delete still counts as success: the installer already tells the
// user to reboot, and the next boot finishes the cleanup.
inline constexpr bool cleanup_ok(CleanupOutcome outcome) noexcept {
    return outcome != CleanupOutcome::Failed;
}

inline constexpr std::wstring_view state_label(FontState state) noexcept {
    switch (state) {
        case FontState::Missing:
            return L"MISSING (soft-keyboard key faces will be blank)";
        case FontState::System:
            return L"present (pre-existing font, not owned by this package)";
        case FontState::Owned:
            return L"present (installed by this package)";
    }
    return L"unknown";
}

// Shown by /status when the font is missing or unregistered. The installer
// installs it automatically, so seeing this text means registration failed.
inline constexpr std::wstring_view missing_hint() noexcept {
    return L"提示：软键盘符号字体缺失，请重新安装本软件包 "
           L"（安装器会自动注册 RoseSymbol），完成后重启。";
}

}  // namespace rose_symbol
}  // namespace imfw
