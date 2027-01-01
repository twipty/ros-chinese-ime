// RosPinyin - Simplified Chinese pinyin IME for ReactOS
// SPDX-License-Identifier: MIT
// See LICENSE and NOTICE.txt at the repository root.
//
// P3: the WenJin on-disk presence probe, split out of wenjin_font.hpp so the
// OS-free half stays compilable by the host tests on Linux without dragging
// <windows.h> into their include chain. The GUI completion dialog and the
// main-window banner must read the same truth as CLI /status, so both
// surfaces call these same two functions (O-S8-2).
//
// CI's Linux syntax pass compiles this header against tools/syntax_stub/
// windows.h; the probe functions are never called by host tests, so the
// stub's declaration-only API is sufficient there.

#ifndef ROSPINYIN_WENJIN_PROBE_HPP
#define ROSPINYIN_WENJIN_PROBE_HPP

#include <windows.h>

#include <cstddef>
#include <cwchar>

#include "wenjin_font.hpp"

namespace rospinyin {
namespace installer {

// Resolve the on-disk path of a WenJin plane inside the system Fonts
// directory. Returns false when the plane index is out of range or the
// Windows directory cannot be queried.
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

// Per-plane existence check on disk. Bit i set = plane i's TTF is present in
// the system Fonts directory. Registration (HKLM Fonts value) is a separate
// fact and keeps its own probe on the CLI side.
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

}  // namespace installer
}  // namespace rospinyin

#endif  // ROSPINYIN_WENJIN_PROBE_HPP
