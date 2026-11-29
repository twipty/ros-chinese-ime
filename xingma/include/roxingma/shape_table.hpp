// RosXingMa - shape-code IME for ReactOS
// SPDX-License-Identifier: MIT
//
// Read-only shape.dat v2 table. All records are validated at load time; a
// failed load leaves the table empty rather than half-populated.

#pragma once

#include <roxingma/shape_dat_format.hpp>

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace roxingma {

class ShapeTable {
public:
    // A candidate entry as exposed to the engine. Text is a view into the
    // loaded blob; it stays valid until load_dat() or destruction.
    struct EntryView {
        std::string_view text;
        std::uint32_t rank;
        std::uint8_t flags;
        std::uint8_t entry_type;

        bool glyph_visible() const noexcept {
            return (flags & shape_dat::kFlagTier) == 0;
        }
        bool composition_only() const noexcept {
            return (flags & shape_dat::kFlagCompositionOnly) != 0;
        }
    };

    // A word entry from LexEntry, exposed to the engine exactly like a
    // single-character entry but with a multi-character UTF-8 text.
    struct WordView {
        std::string_view text;
        std::uint32_t rank;
        std::uint8_t flags;

        bool glyph_visible() const noexcept {
            return (flags & shape_dat::kFlagTier) == 0;
        }
        bool composition_only() const noexcept {
            return (flags & shape_dat::kFlagCompositionOnly) != 0;
        }
    };

    ShapeTable() = default;
    // Views point into blob_; a default copy/move would leave them pointing
    // at the source object (or its freed SSO buffer). Tables travel as
    // shared_ptr<const ShapeTable> snapshots only.
    ShapeTable(const ShapeTable&) = delete;
    ShapeTable& operator=(const ShapeTable&) = delete;
    ShapeTable(ShapeTable&&) = delete;
    ShapeTable& operator=(ShapeTable&&) = delete;

    // Validate and adopt the blob. Returns the number of entries loaded, or 0
    // on any validation failure (the table is then empty()). The bytes are
    // COPIED into the table (P3 fix): EntryView/WordView point into that
    // internal copy, so the caller need not keep the source buffer alive.
    // This makes a shared_ptr<const ShapeTable> a self-contained snapshot for
    // ShapeStore/ShapeScheme; a 1-3 MB copy happens once per load, not per key.
    std::size_t load_dat(std::string_view bytes);

    void clear() noexcept;
    bool empty() const noexcept { return entries_.empty(); }
    std::size_t entry_count() const noexcept { return entries_.size(); }
    std::size_t code_count() const noexcept { return codes_.size(); }

    // Exact lookup. Returns {pointer, count}; count == 0 means no match.
    // Entries are in rank order as stored in the dat. The pointer is a view
    // into the loaded blob and stays valid until load_dat()/destruction.
    std::pair<const EntryView*, std::size_t> lookup(
        std::string_view code) const noexcept;

    // Prefix and exact tests. prefix("a") is true when some code starts with
    // "a", including the exact code "a" itself.
    bool is_prefix(std::string_view prefix) const noexcept;
    bool is_code(std::string_view code) const noexcept;

    // Word-table lookup, same {pointer, count} contract as lookup(). An empty
    // count means no word code matches. The first word candidate outranks the
    // single-character candidates of the same code (P2 word-first rule).
    std::pair<const WordView*, std::size_t> lookup_words(
        std::string_view code) const noexcept;
    bool is_word_code(std::string_view code) const noexcept;

    const std::string& name() const noexcept { return name_; }
    const std::string& alphabet() const noexcept { return alphabet_; }
    std::uint8_t max_code_len() const noexcept { return max_code_len_; }
    std::uint8_t auto_commit() const noexcept { return auto_commit_; }

private:
    struct CodeRecord {
        std::string key;
        std::size_t first;
        std::size_t count;
    };

    std::vector<EntryView> entries_;
    std::vector<CodeRecord> codes_;
    std::vector<WordView> word_entries_;
    std::vector<CodeRecord> word_codes_;
    std::string blob_;  // owns the bytes every string_view above points into
    std::string name_;
    std::string alphabet_;
    std::uint8_t max_code_len_ = 0;
    std::uint8_t auto_commit_ = 0;
};

}  // namespace roxingma
