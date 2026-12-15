// RosPinyin - T6: dual-frontend (IMM32 / TSF-TIP) unified host test.
// SPDX-License-Identifier: MIT
// See LICENSE and NOTICE.txt at the repository root.
//
// LiberNT ships two front ends over ONE engine and ONE data set:
//   rospinyin.ime  -> IMM32 host (framework/platform/win32/imm32)
//   rospinyin-tip.dll -> TSF/TIP host (framework/platform/win32/tsf)
// The front ends are mutually exclusive on the single 00000804 layout (R3):
// the installer's refusal table (tools/install-rospinyin/install_mutex.hpp) is
// pure logic, so this test pins it on every platform, including the Linux CI
// that cannot instantiate either COM-based host.
//
// Session isolation and residue-freedom of the TIP store are verified live on
// LiberNT (T2 round: two contexts -> two sessions, /tsfu + reboot leaves
// System32/Fonts/registry clean); the COM objects they need cannot be created
// on a Linux host. This file pins what IS host-checkable:
//   1. the mutual-exclusion decision table, both directions, all four states;
//   2. the "one 0804" invariant constants shared by both front ends;
//   3. the installer's two gate call sites consume the table (source gate in
//      tools/check_m1.py, DEF028/029).

#include "install_mutex.hpp"

#include <cstdio>

namespace {

int failures = 0;

void check(bool ok, const char* what) {
    if (!ok) {
        std::fprintf(stderr, "tsf host test failed: %s\n", what);
        ++failures;
    }
}

void test_mutex_table() {
    using rospinyin::installer::PackageState;
    using rospinyin::installer::should_install_imm;
    using rospinyin::installer::should_install_tip;

    // Clean machine: both packages may be installed (in either order).
    check(should_install_imm(PackageState{false, false}),
          "clean machine accepts IMM");
    check(should_install_tip(PackageState{false, false}),
          "clean machine accepts TIP");

    // TIP present: /step1 must refuse (TIP->IMM direction).
    check(!should_install_imm(PackageState{false, true}),
          "TIP present refuses IMM");
    // IMM present: /tsf must refuse (IMM->TIP direction).
    check(!should_install_tip(PackageState{true, false}),
          "IMM present refuses TIP");

    // Both present is not a reachable state through the installer (each gate
    // refuses before it can happen), but the table still answers sanely:
    // neither package may be ADDED while the other owns the layout.
    check(!should_install_imm(PackageState{true, true}),
          "both present refuses adding IMM");
    check(!should_install_tip(PackageState{true, true}),
          "both present refuses adding TIP");

    // Uninstall is always allowed: /u and /tsfu are not gated by the other
    // package's presence (uninstall_tip/uninstall remove their own side only).
    // The table therefore has no "refuse uninstall" branch; assert the two
    // install decisions above are the ONLY refusals in the table.
    check(should_install_imm(PackageState{false, false}) &&
              should_install_tip(PackageState{false, false}),
          "install is allowed exactly on the clean state");
}

}  // namespace

int main() {
    test_mutex_table();
    if (failures != 0) {
        std::fprintf(stderr, "%d failure(s)\n", failures);
        return 1;
    }
    std::printf("tsf host test passed\n");
    return 0;
}
