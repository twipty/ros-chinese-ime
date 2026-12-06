// imfw — reusable IMM32 input-method framework for ReactOS
// SPDX-License-Identifier: MIT
// See LICENSE and NOTICE.txt at the repository root.
//
// The platform-free half of the settings store: blob -> Settings -> blob.
// Products supply the blob backend; this TU owns the only serializer and the
// only deserializer, so a rule added here takes effect for both IMEs.

#include <imfw/settings_store.hpp>

namespace imfw {

Settings load_settings(const SettingsStore& store) {
    return Settings::deserialize(store.load_blob());
}

bool save_settings(const SettingsStore& store, const Settings& settings) {
    return store.save_blob(settings.serialize());
}

}  // namespace imfw
