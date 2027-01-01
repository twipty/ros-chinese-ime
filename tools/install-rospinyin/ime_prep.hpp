// RosPinyin - Simplified Chinese pinyin IME for ReactOS
// SPDX-License-Identifier: MIT
// See LICENSE and NOTICE.txt at the repository root.
//
// P2: close an already-loaded RosPinyin layout before installing. On
// ReactOS 0.4.16, ImmInstallIMEW unloads a same-file IME by itself and
// returns NULL (our error 3) when that internal unload is refused -- and
// win32k refuses exactly one case: the layout being the session base layout
// (kbdlayout.c, co_IntUnloadKeyboardLayoutEx; verified against both master
// and the 0.4.16-release tag). Loading and reordering a plain English layout
// first moves the base layout aside, so UnloadKeyboardLayout succeeds and
// the install completes without the M4 §9.1 reboot dance.
//
// This is the same kernel path ImmInstallIMEW already exercises internally,
// done proactively and with diagnostics instead of a cryptic error code.
// The M0 red line is about never making RosPinyin the default layout --
// making English the base layout here is the opposite move and is safe.
//
// Header-only so both entry points (CLI /step2 and the GUI installer, which
// delegates /step2 to the embedded CLI) share one implementation.

#ifndef ROSPINYIN_INSTALLER_IME_PREP_HPP
#define ROSPINYIN_INSTALLER_IME_PREP_HPP

#include <windows.h>
#include <imm.h>

#include <cstddef>

namespace rospinyin {
namespace installer {

// Find a loaded keyboard layout whose IME file (case-insensitive file-title
// match) equals `ime_file` -- i.e. "our IME and currently enabled". Returns
// true and the HKL when found.
inline bool find_layout_by_ime_file(const wchar_t* ime_file, HKL* out) {
    int count = GetKeyboardLayoutList(0, nullptr);
    if (count <= 0) {
        return false;
    }
    HKL* layouts = new HKL[count];
    count = GetKeyboardLayoutList(count, layouts);
    bool found = false;
    for (int i = 0; i < count; ++i) {
        wchar_t name[MAX_PATH]{};
        // IME layouts answer with their .ime path; plain layouts do not.
        if (ImmGetIMEFileNameW(layouts[i], name, MAX_PATH) <= 0) {
            continue;
        }
        const wchar_t* title = name;
        for (const wchar_t* p = name; *p != L'\0'; ++p) {
            if (*p == L'\\') {
                title = p + 1;
            }
        }
        if (_wcsicmp(title, ime_file) == 0) {
            if (out != nullptr) {
                *out = layouts[i];
            }
            found = true;
            break;
        }
    }
    delete[] layouts;
    return found;
}

// Close (unload) a loaded layout. Activating and reordering the plain
// English layout first is mandatory on ReactOS: unloading the session base
// layout is the one refused case, and KLF_REORDER is what moves
// gspklBaseLayout aside. `was` receives the HKL value for diagnostics even
// when the unload fails.
inline bool rose_layout_close(HKL hkl, unsigned* was) {
    if (was != nullptr) {
        *was = static_cast<unsigned>(
            reinterpret_cast<std::uintptr_t>(hkl));
    }
    const HKL en = LoadKeyboardLayoutW(L"00000409",
                                       KLF_ACTIVATE | KLF_REORDER);
    if (en == nullptr) {
        return false;
    }
    return UnloadKeyboardLayout(hkl) != FALSE;
}

}  // namespace installer
}  // namespace rospinyin

#endif  // ROSPINYIN_INSTALLER_IME_PREP_HPP
