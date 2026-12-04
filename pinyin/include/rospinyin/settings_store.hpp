// RosPinyin - Simplified Chinese pinyin IME for ReactOS
// SPDX-License-Identifier: MIT
//
// M6: persistence seam for the unified imfw::Settings object. Same pattern as
// dat_source.hpp: the Win32 implementation (host/settings_store_win.cpp) reads
// and atomically writes <SystemDirectory>\rospinyin-settings.dat; host builds
// get the weak in-memory stubs in src/settings_store.cpp so Windows-free tests
// can prove the round-trip without a filesystem. A missing/corrupt/oversized
// file yields default settings silently — never a popup, never a crash (AC2).

#pragma once

#include <imfw/settings.hpp>

#include <string>

namespace rospinyin {

// Read the persisted settings. Missing / corrupt / oversized => defaults.
imfw::Settings load_settings();

// Persist the whole aggregate in one atomic blob. Returns false on failure;
// a failed write never aborts typing (the in-memory value still applies).
bool save_settings(const imfw::Settings& settings);

// Blob-level seam: raw bytes in/out. Kept separate so the Win32 layer owns the
// atomic write and the host layer can be reset between test cases.
std::string load_settings_blob();
bool save_settings_blob(const std::string& blob);

// Host-test only: reset the in-memory store. Win32 build ignores this (the
// declaration exists so the test links in both configurations).
void clear_settings_for_test();

// The temp-path policy is host-testable and shared with the Win32 writer.
std::wstring settings_temp_path(const std::wstring& path);

}  // namespace rospinyin
