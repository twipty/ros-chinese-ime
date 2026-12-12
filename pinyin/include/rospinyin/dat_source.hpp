// RosPinyin - Simplified Chinese pinyin IME for ReactOS
// SPDX-License-Identifier: MIT
//
// Scheme-owned data loading (framework gap G2, framework-side disposition:
// the framework no longer loads, holds or passes a code table — the scheme
// owns its data end to end).
//
// Two layers:
//   * load_builtin_table()    — platform-independent, fills the embedded
//                               fallback table (pinyin data lives in the
//                               plugin, not the framework).
//   * load_system_table()     — reads <SystemDirectory>\rospinyin.dat and
//                               parses it through the generic imfw::CodeTable.
//                               The file read needs Win32, so the
//                               Windows-only implementation lives in
//                               pinyin/host/dat_source_win.cpp and is a member
//                               of rospinyin-engine on Windows (X2-e2); host
//                               tests and any non-Windows build get the weak
//                               stub in pinyin/src/dat_source.cpp instead.
//
// Loading strategy: prefer the .dat; if it is missing or corrupt, fall back
// to the built-in table so the IME stays usable on a bare installation.

// status: candidate — data source policy; DEF-004 added the temp-path strategy

#pragma once

#include <imfw/code_table.hpp>

#include <memory>
#include <string>

namespace rospinyin {

// Read-only view of the scheme's current data. Reloads replace the pointer;
// sessions created earlier keep their shared reference alive.
using TablePtr = std::shared_ptr<const imfw::CodeTable>;

// Fill `out` with the embedded fallback table. Always succeeds (the table is
// compiled in). Defined in pinyin/src/scheme.cpp next to the data.
void load_builtin_table(imfw::CodeTable& out);

// Try the system-directory .dat (Windows implementation in
// pinyin/host/dat_source_win.cpp). Returns nullptr when the file is missing,
// unreadable or invalid. On Windows the stub does not exist at all
// (ROSPINYIN_REQUIRE_SYSTEM_TABLE), so a build without the real implementation
// does not link.
TablePtr load_system_table();

// The scheme's load path: .dat first, builtin fallback otherwise.
TablePtr load_pinyin_table();

// M5 user data: two independent files in the M4 dat directory (no registry,
// per S0). Both are scheme-owned, like the dat files. A missing/corrupt/
// oversized file is a *silent* empty/default value, never a popup (AC4).
//
//   * load/save_user_lexicon() -- the self-learning word blob (UserLexicon
//     serialize format). Stored as bytes to keep this header free of the
//     user_lexicon dependency.
//   * load/save_sentence_enabled() -- whole-sentence switch, default ON.
//
// Win32 implementation in pinyin/host/user_data_win.cpp (same weak-symbol
// pattern as load_system_table()); non-Windows builds get the stub below.
std::string load_user_lexicon();
bool save_user_lexicon(const std::string& blob);
bool load_sentence_enabled();
bool save_sentence_enabled(bool enabled);

// Windows-free helper for the atomic user-data write policy: given the final
// target path, return a sibling temporary path. The Win32 implementation in
// user_data_win.cpp writes there first and then MoveFileExW-replaces the
// target, so a crash mid-write cannot truncate the live file. Kept in this
// header so the *policy* is host-testable; the Win32 calls themselves are not.
std::wstring user_data_temp_path(const std::wstring& path);

}  // namespace rospinyin
