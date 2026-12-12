// imfw — reusable IMM32 input-method framework for ReactOS
// SPDX-License-Identifier: MIT
// See LICENSE and NOTICE.txt at the repository root.
//
// M6 / S0 decision 2026-12-06: the ONE persistence seam for imfw::Settings.
// The framework owns the value object and its serialize/deserialize rules;
// a product (or a non-Windows frontend) owns only the blob-level storage.
// That split lets pinyin and shape keep separate files without duplicating
// the settings policy in two codebases.
//
// Platform-free: no Windows headers, no file paths, no product names.

// status: candidate — settings persistence; every new setting edits it

#pragma once

#include <imfw/settings.hpp>

#include <string>

namespace imfw {

// Blob-level storage. Implementations decide where bytes live (a file under
// Port::system_data_dir(), an in-memory string for host tests, a Haiku
// settings file); they never interpret the bytes.
class SettingsStore {
public:
    virtual ~SettingsStore() = default;

    // Missing / corrupt / oversized blob => empty string, which deserializes
    // to field-by-field defaults. Never throws at the caller.
    virtual std::string load_blob() const = 0;

    // Atomic if the platform supports it. Returns false on failure; a failed
    // write must never abort typing or close the settings dialog.
    virtual bool save_blob(const std::string& blob) const = 0;
};

// In-memory reference implementation, used by host tests and by any frontend
// that has no persistent store yet.
class MemorySettingsStore final : public SettingsStore {
public:
    std::string load_blob() const override { return blob_; }
    bool save_blob(const std::string& blob) const override {
        blob_ = blob;
        return true;
    }
    void clear() const { blob_.clear(); }

private:
    mutable std::string blob_;
};

// The framework's orchestration: one serializer, one deserializer, shared by
// every product. Defined in src/settings_store.cpp.
Settings load_settings(const SettingsStore& store);
bool save_settings(const SettingsStore& store, const Settings& settings);

}  // namespace imfw
