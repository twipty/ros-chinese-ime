// RosXingMa - shape-code IME for ReactOS
// SPDX-License-Identifier: MIT
//
// The shape product's imfw::Scheme implementation. Windows-free: it reads an
// immutable table snapshot from ShapeStore and hands it to ShapeSession.
// The framework owns all IMM32 plumbing; this class only answers "which
// scheme am I, which keys are mine, which engine do I build".

#pragma once

#include <imfw/scheme.hpp>

#include <roxingma/shape_store.hpp>

#include <memory>

namespace roxingma {

class ShapeScheme final : public imfw::Scheme {
public:
    // Standalone/default scheme: no table source, therefore transparent.
    ShapeScheme();
    // Borrowed store: the caller owns it and must outlive the scheme.
    explicit ShapeScheme(ShapeStore& store) noexcept;

    // ---- identity --------------------------------------------------------
    const wchar_t* ui_server_class() const override;
    const wchar_t* composition_class() const override;
    const wchar_t* candidate_class() const override;
    const wchar_t* toolbar_class() const override;
    const wchar_t* toolbar_label() const override;
    const wchar_t* toolbar_state_label(bool open) const override;

    // ---- shared-UI identity (per-product, never compiled into framework) --
    const wchar_t* soft_keyboard_class() const override;
    const wchar_t* settings_dialog_class() const override;
    const wchar_t* settings_title() const override;
    // Owner decision 2026-12-06: the shape product has no deferred features
    // to advertise, so the settings dialog omits that section entirely.
    const wchar_t* const* deferred_settings_items(
        std::size_t* count) const override;
    const char* settings_file_stem() const override;
    // Owner decision 2026-12-06: whole-sentence decoding is pinyin-only; the
    // shape toolbar must not show a switch that does nothing.
    UiCapabilities ui_capabilities() const noexcept override;

    // ---- key policy ------------------------------------------------------
    char32_t input_char(std::uint32_t vk) const override;
    bool is_input_char(char32_t cp) const override;
    std::u32string punctuation(char32_t ch) const override;

    // ---- engine / data ---------------------------------------------------
    std::unique_ptr<imfw::Engine> create_engine() const override;
    void reload_data() const override;
    // M6: the one settings snapshot behind the dialog and the toolbar.
    imfw::Settings settings() const override;
    // G3 (ImeConfigure): opens the shared dialog on this product's Settings,
    // then lets the framework rebuild sessions from the saved snapshot.
    bool configure(void* parent) const override;
    bool toggle_punctuation_mode() const override;
    // Character width is a per-session flag on the shape side; no persisted
    // toggle is implemented here (the framework default is a no-op).
    std::uint32_t accent_rgb() const noexcept override;

private:
    std::unique_ptr<ShapeStore> owned_store_;  // default-constructed case
    ShapeStore& store_;
    // Logical-const refresh: the store is read once and cached until
    // configure()/reload_data() invalidate it. Mutable so a const Scheme can
    // still serve the framework's read-only contract.
    mutable imfw::Settings settings_;
    mutable bool settings_loaded_ = false;
};

}  // namespace roxingma
