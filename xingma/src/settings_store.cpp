// RosXingMa - shape-code IME for ReactOS
// SPDX-License-Identifier: MIT
// See LICENSE and NOTICE.txt at the repository root.
//
// Non-Windows half of the settings store: host tests and any non-Win32
// frontend keep the blob in memory. The Win32 backend defines the two blob
// functions strongly, shadowing these weak stubs in the shipped .ime. The
// orchestration (serialize/deserialize) lives here and in no other TU, so
// the strong backend can never disagree with it.

#include <roxingma/settings_store.hpp>

#include <imfw/settings_store.hpp>

#if defined(__GNUC__) || defined(__clang__)
#define RXM_WEAK __attribute__((weak))
#else
#define RXM_WEAK
#endif

namespace roxingma {

std::wstring settings_temp_path(const std::wstring& path) {
    return path + L".tmp";
}

namespace {
std::string g_settings_blob;
constexpr std::size_t kMaxSettingsBytes = 4u * 1024u * 1024u;
}  // namespace

RXM_WEAK std::string load_settings_blob() { return g_settings_blob; }

RXM_WEAK bool save_settings_blob(const std::string& blob) {
    if (blob.size() > kMaxSettingsBytes) return false;
    g_settings_blob = blob;
    return true;
}

// Strong on purpose: GNU ld 14 does not extract an archive member merely to
// satisfy an undefined reference with a weak definition, so a weak test-only
// reset silently drops out of scheme_contract_test.exe. No other TU defines
// this symbol (the Win32 backend only overrides the two blob functions).
void clear_settings_for_test() { g_settings_blob.clear(); }

namespace {

// Same adapter shape as the pinyin product, but a different blob backend:
// the two IMEs share the framework's serializer, not their settings file.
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

}  // namespace roxingma
