// RosXingMa - shape-code IME for ReactOS
// SPDX-License-Identifier: MIT
// See LICENSE and NOTICE.txt at the repository root.
//
// M6 persistence seam for the unified imfw::Settings object. Same shape as
// the pinyin product's store so the two IMEs share one policy but never share
// a file: this one owns roxingma-settings.dat under the platform's system
// data directory. Host builds keep the blob in memory; the Win32 backend in
// host/settings_store_win.cpp supplies the atomic file implementation.

#pragma once

#include <imfw/settings.hpp>

#include <string>

namespace roxingma {

// Read the persisted settings. Missing / corrupt / oversized => defaults.
imfw::Settings load_settings();

// Persist the whole aggregate in one atomic blob. A failed write never
// aborts typing; the in-memory value still applies for this process.
bool save_settings(const imfw::Settings& settings);

// Blob-level seam: raw bytes in/out, so the Win32 layer owns the atomic
// write and host tests can reset the store between cases.
std::string load_settings_blob();
bool save_settings_blob(const std::string& blob);

// Host-test only reset. Declared in both configurations so the same test
// source links everywhere (the file backend needs no in-memory reset).
void clear_settings_for_test();

// Temp-path policy, shared with the Win32 writer.
std::wstring settings_temp_path(const std::wstring& path);

}  // namespace roxingma
