// RosPinyin - Simplified Chinese pinyin IME for ReactOS
// SPDX-License-Identifier: MIT
// See LICENSE and NOTICE.txt at the repository root.
//
// P10: the optional WenJin Ming/Song font pack (three plane-split TTFs). This
// header owns file names, full SHA-256s, ownership bit semantics and every
// user-facing string, so host tests can detect drift without a guest. P3
// (2027-01-01) moves the on-disk presence probe here too (wenjin_font_path /
// wenjin_present_mask): the GUI completion dialog and the main-window banner
// must read the same truth as CLI /status, from one implementation.
//
// Why a second channel instead of extending droid_font.hpp: the Droid pack
// replaces the font the ReactOS UI *substitutes* (dropped in 0.4.17-dev),
// while this pack adds glyph coverage for the extended planes. Droid must
// never overwrite a font the OS shipped; WenJin always installs its own three
// files. Two different rules, two tables.
//
// The three files are ALL-OR-NOTHING: a partial install renders some
// codepoints and tofu for others, which is worse than none at all.

#ifndef ROSPINYIN_WENJIN_FONT_HPP
#define ROSPINYIN_WENJIN_FONT_HPP

// P3: the presence probe uses Win32 only (GetWindowsDirectoryW /
// GetFileAttributesW). CI's Linux syntax pass compiles this header against
// tools/syntax_stub/windows.h, so a direct include keeps callers simple.
#include <windows.h>

#include <cstddef>
#include <cwchar>
#include <string>
#include <string_view>

namespace rospinyin {
namespace installer {

// Ownership bitmask (DWORD) in our own HKCU install key. Bit i = plane i was
// installed by this package and may be removed by /u. Anything we did not set
// is never touched -- same discipline as DroidFontOwned, one bit per file.
inline constexpr wchar_t kWenjinOwnedValue[] = L"WenJinFontOwned";

inline constexpr unsigned kWenjinPlaneCount = 3;
inline constexpr unsigned kWenjinAllMask = 0x7u;

struct WenjinPlane {
    const wchar_t* file;    // file name inside the pack, used in Fonts\ verbatim
    const wchar_t* tag;     // short label for /status and messages ("P0")
    const wchar_t* family;  // GDI family name -- must equal plane_face_name()
    unsigned long long size;
    const char* sha256;     // full 64 hex chars, from the pack's SHA256SUMS.txt
};

// Source of truth: docs/font/WENJIN-PACK.md §3 and the pack's SHA256SUMS.txt.
// A changed byte here means the pack was rebuilt -- update both together.
inline constexpr WenjinPlane kWenjinPlanes[kWenjinPlaneCount] = {
    {L"WenJinMinchoP0-Regular.ttf", L"P0", L"WenJin Mincho Plane 0",
     21796408ULL,
     "2128e910bb0b335011470f38309678ca83a5f8116a09629d3b37c21b71de7f76"},
    {L"WenJinMinchoP2-Regular.ttf", L"P2", L"WenJin Mincho Plane 2",
     29163328ULL,
     "62d6cde53928e610c1d836646885b5a20937847c2f0df35de4a8de234fe700bf"},
    {L"WenJinMinchoP3-Regular.ttf", L"P3", L"WenJin Mincho Plane 3",
     6050252ULL,
     "1a782d99ba924eb5b80a0dabd57d6f49dd04abcbcf61459e23bac28aef39a270"},
};

inline constexpr unsigned wenjin_bit(unsigned plane) {
    return 1u << plane;
}

// P2 (2027-01-01): the per-plane removal predicate is gone. Uninstall never
// removes WenJin fonts (owner decision); the ownership bitmask stays for
// /fontinstall bookkeeping and /status reporting only.

// HKLM Fonts stores "fileName (TrueType)" as the value name. Built here (not
// in install.cpp) so the exact spelling is pinned by a host test rather than
// assembled ad hoc at three call sites.
inline std::wstring wenjin_reg_value_name(unsigned plane) {
    std::wstring out = kWenjinPlanes[plane].file;
    out += L" (TrueType)";
    return out;
}

// "P0, P2" -- the planes a mask selects, in table order.
inline std::wstring wenjin_plane_list(unsigned mask) {
    std::wstring out;
    for (unsigned i = 0; i < kWenjinPlaneCount; ++i) {
        if ((mask & wenjin_bit(i)) == 0) continue;
        if (!out.empty()) out += L", ";
        out += kWenjinPlanes[i].tag;
    }
    return out;
}

inline unsigned wenjin_count(unsigned mask) {
    unsigned n = 0;
    for (unsigned i = 0; i < kWenjinPlaneCount; ++i) {
        if (mask & wenjin_bit(i)) ++n;
    }
    return n;
}

// /status and the failure message both need "which one is missing" by name.
inline std::wstring wenjin_missing_list(unsigned present_mask) {
    return wenjin_plane_list(kWenjinAllMask & ~present_mask);
}

// P3 (moved from install.cpp): resolve the on-disk path of a WenJin plane
// inside the system Fonts directory. Returns false when the plane index is
// out of range or the Windows directory cannot be queried.
inline bool wenjin_font_path(unsigned plane, wchar_t* out, std::size_t cch) {
    if (plane >= kWenjinPlaneCount) return false;
    UINT n = GetWindowsDirectoryW(out, static_cast<UINT>(cch));
    if (n == 0 || n >= cch) return false;
    static constexpr wchar_t suffix[] = L"\\Fonts\\";
    const wchar_t* file = kWenjinPlanes[plane].file;
    if (std::wcslen(out) + std::wcslen(suffix) + std::wcslen(file) >= cch) {
        return false;
    }
    std::wcscat(out, suffix);
    std::wcscat(out, file);
    return true;
}

// P3 (moved from install.cpp): per-plane existence check on disk. Bit i set =
// plane i's TTF is present in the system Fonts directory. Registration (HKLM
// Fonts value) is a separate fact and keeps its own probe on the CLI side.
inline unsigned wenjin_present_mask() {
    unsigned mask = 0;
    for (unsigned i = 0; i < kWenjinPlaneCount; ++i) {
        wchar_t path[MAX_PATH]{};
        if (!wenjin_font_path(i, path, MAX_PATH)) continue;
        if (GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES) {
            mask |= wenjin_bit(i);
        }
    }
    return mask;
}

// Four states, matching droid_font_state_label's vocabulary so /status reads
// the same way for both packs:
//   none              -> MISSING (extended-plane glyphs fall back to tofu)
//   all, none owned   -> system fonts, not ours to remove
//   all, some/all own -> installed by this package (with the plane list)
//   partial           -> INCOMPLETE n/3 (missing P3): refuses to guess
inline std::wstring wenjin_state_label(unsigned present_mask,
                                       unsigned owned_mask) {
    const unsigned total = wenjin_count(present_mask);
    if (total == 0) {
        return L"MISSING (扩展区字形可能显示 ? 方框)";
    }
    if (total < kWenjinPlaneCount) {
        std::wstring out = L"INCOMPLETE ";
        out += std::to_wstring(total);
        out += L"/3 (missing ";
        out += wenjin_missing_list(present_mask);
        out += L")";
        return out;
    }
    std::wstring out = L"present 3/3 (P0, P2, P3)";
    const unsigned owned = wenjin_count(owned_mask);
    if (owned == 0) {
        out += L" (system fonts, not owned by RosPinyin)";
    } else if (owned == kWenjinPlaneCount) {
        out += L" — RosPinyin 字体包";
    } else {
        out += L" (mixed: owned ";
        out += wenjin_plane_list(owned_mask);
        out += L")";
    }
    return out;
}

// Files on disk but a missing HKLM Fonts value is a real ReactOS failure mode
// (the font loads for this session only). Keep the count visible instead of
// collapsing both facts into one line.
inline std::wstring wenjin_reg_label(unsigned registered_mask) {
    std::wstring out = std::to_wstring(wenjin_count(registered_mask));
    out += L"/3";
    if ((registered_mask & kWenjinAllMask) != kWenjinAllMask) {
        out += L" (missing ";
        out += wenjin_missing_list(registered_mask);
        out += L")";
    }
    return out;
}

inline std::wstring_view wenjin_status_hint(unsigned present_mask,
                                           unsigned registered_mask) {
    if ((present_mask & kWenjinAllMask) == kWenjinAllMask &&
        (registered_mask & kWenjinAllMask) == kWenjinAllMask) {
        return L"";
    }
    if ((present_mask & kWenjinAllMask) == 0) {
        return L"提示：[全] 模式的生僻字需要文津三件套。解包后执行 "
               L"/fontinstall <解包目录>，三件齐备才会写入，完成后重启。";
    }
    return L"提示：文津三件套不完整或缺注册值。[全] 模式会显示方框。"
           L"请重跑 /fontinstall <解包目录> 补齐三件，然后重启。";
}

inline std::wstring_view wenjin_usage_line() {
    return L"  /fontinstall <dir>        optional WenJin 3-plane font pack "
           L"(all-or-nothing)\n";
}

}  // namespace installer
}  // namespace rospinyin

#endif  // ROSPINYIN_WENJIN_FONT_HPP
