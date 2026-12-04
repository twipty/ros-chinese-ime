// RosPinyin - Simplified Chinese pinyin IME for ReactOS
// SPDX-License-Identifier: MIT
//
// Non-Windows settings store: host tests and any non-Windows build keep the
// blob in memory. Mirrors dat_source.cpp's weak-symbol pattern: the Win32
// implementation in host/settings_store_win.cpp defines these strongly under
// ROSPINYIN_REQUIRE_SYSTEM_TABLE, so the weak stubs below compile out there.

#include <rospinyin/settings_store.hpp>

#if defined(__GNUC__) || defined(__clang__)
#define RPY_WEAK __attribute__((weak))
#else
#define RPY_WEAK
#endif

namespace rospinyin {

std::wstring settings_temp_path(const std::wstring& path) {
    return path + L".tmp";
}

#if !defined(ROSPINYIN_REQUIRE_SYSTEM_TABLE)
namespace {
std::string g_settings_blob;
constexpr std::size_t kMaxSettingsBytes = 4u * 1024u * 1024u;
}  // namespace

RPY_WEAK std::string load_settings_blob() { return g_settings_blob; }

RPY_WEAK bool save_settings_blob(const std::string& blob) {
    if (blob.size() > kMaxSettingsBytes) return false;
    g_settings_blob = blob;
    return true;
}

RPY_WEAK void clear_settings_for_test() { g_settings_blob.clear(); }
#endif

imfw::Settings load_settings() {
    return imfw::Settings::deserialize(load_settings_blob());
}

bool save_settings(const imfw::Settings& settings) {
    return save_settings_blob(settings.serialize());
}

}  // namespace rospinyin
