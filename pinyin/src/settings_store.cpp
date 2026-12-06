// RosPinyin - Simplified Chinese pinyin IME for ReactOS
// SPDX-License-Identifier: MIT
//
// Non-Windows settings store: host tests and any non-Windows build keep the
// blob in memory. Mirrors dat_source.cpp's weak-symbol pattern: the Win32
// implementation in host/settings_store_win.cpp defines these strongly under
// ROSPINYIN_REQUIRE_SYSTEM_TABLE, so the weak stubs below compile out there.

#include <rospinyin/settings_store.hpp>

#include <imfw/settings_store.hpp>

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

namespace {

// Adapts this product's blob backend to the framework's SettingsStore seam.
// The Win32 backend still supplies the strong blob functions; only the
// serialization policy moved to the framework (one serializer for both IMEs).
class ProductSettingsStore final : public imfw::SettingsStore {
public:
    std::string load_blob() const override { return load_settings_blob(); }
    bool save_blob(const std::string& blob) const override {
        return save_settings_blob(blob);
    }
};

const imfw::SettingsStore& store() {
    static const ProductSettingsStore instance;
    return instance;
}

}  // namespace

imfw::Settings load_settings() { return imfw::load_settings(store()); }

bool save_settings(const imfw::Settings& settings) {
    return imfw::save_settings(store(), settings);
}

}  // namespace rospinyin
