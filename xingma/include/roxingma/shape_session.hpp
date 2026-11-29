// RosXingMa - shape-code IME for ReactOS
// SPDX-License-Identifier: MIT
//
// Shape-code input session on top of a validated ShapeTable. Implements the
// framework's platform-independent engine contract (imfw::Engine); the
// framework header is read-only and is not modified by xingma.

#pragma once

#include <imfw/engine.hpp>

#include <roxingma/shape_table.hpp>

#include <cstddef>
#include <memory>
#include <string>
#include <vector>

namespace roxingma {

class ShapeSession final : public imfw::Engine {
public:
    // The table is borrowed: it must outlive the session. A null or empty
    // table makes the session transparent (no keys absorbed).
    explicit ShapeSession(const ShapeTable* table) noexcept;
    // Owning snapshot: keeps the table (and its internal dat bytes) alive for
    // the whole session even if ShapeStore swaps in a new generation.
    explicit ShapeSession(std::shared_ptr<const ShapeTable> table) noexcept;

    imfw::Result feed(char32_t codepoint) override;
    imfw::Result backspace() override;
    imfw::Result cancel() override;
    imfw::Result commit_text(const std::u32string& text) override;
    imfw::Result commit_raw() override;
    void on_select(bool selected) override;

    const std::string& composition() const noexcept { return composition_; }

private:
    void recompute();
    void clear_state() noexcept;
    bool is_input_letter(char32_t codepoint) const noexcept;

    // Declared before table_ so it is constructed first and destroyed last.
    std::shared_ptr<const ShapeTable> owner_;
    const ShapeTable* table_;
    std::string composition_;
    std::vector<imfw::Candidate> candidates_;
    std::vector<std::string> segments_;  // the matched code prefix, when any
    bool active_ = true;
};

}  // namespace roxingma
