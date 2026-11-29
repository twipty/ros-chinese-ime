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

    // ---- key policy ------------------------------------------------------
    char32_t input_char(std::uint32_t vk) const override;
    bool is_input_char(char32_t cp) const override;
    std::u32string punctuation(char32_t ch) const override;

    // ---- engine / data ---------------------------------------------------
    std::unique_ptr<imfw::Engine> create_engine() const override;
    void reload_data() const override;
    // G3 (ImeConfigure) is wired when the config tool arrives in P4; the
    // framework's default "decline" stays in force until then.
    bool configure(void* parent) const override;

private:
    std::unique_ptr<ShapeStore> owned_store_;  // default-constructed case
    ShapeStore& store_;
};

}  // namespace roxingma
