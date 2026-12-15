// RosPinyin installer - IMM/TIP mutual-exclusion decision table (pure logic).
// SPDX-License-Identifier: MIT
// See LICENSE and NOTICE.txt at the repository root.
//
// One 00000804 layout cannot carry both an IMM32 layout (rospinyin.ime,
// installed by /step1../step2) and a TSF/TIP profile (rospinyin-tip.dll,
// installed by /tsf). The two packages are mutually exclusive in BOTH
// directions (R3). The predicates that read the registry/files stay in
// install.cpp (Windows-only); the DECISION lives here so the host-side test
// (tests/tsf_host_test.cpp) can pin the table on every platform, exactly
// like install_steps.hpp pins the step sequence.

#pragma once

// No <windows.h>: the decision table must compile on the Linux host suite,
// exactly like install_steps.hpp and platform_guard.hpp.

namespace rospinyin {
namespace installer {

// Sampled state of one machine. Every field is read by install.cpp before
// the decision is asked; nothing here touches the registry or the disk.
struct PackageState {
    // IMM side (/step1../step2 ran): the HKCU\SOFTWARE\RosPinyin\Install
    // HKL marker exists, or rospinyin.ime sits in the system directory.
    bool imm_installed{false};
    // TIP side (/tsf ran): the CLSID key is registered, or
    // rospinyin-tip.dll sits in the system directory.
    bool tip_installed{false};
};

// /step1 is refused while a TIP package is present: installing an IMM
// layout on the same 0804 would leave two input methods competing for one
// layout id, and the shell could not tell which one a keystroke belongs to.
inline bool should_install_imm(const PackageState& state) {
    return !state.tip_installed;
}

// /tsf is refused while the IMM package is present: same ambiguity, other
// direction. The user must run /u first so the machine returns to a state
// where the 0804 layout is free.
inline bool should_install_tip(const PackageState& state) {
    return !state.imm_installed;
}

}  // namespace installer
}  // namespace rospinyin
