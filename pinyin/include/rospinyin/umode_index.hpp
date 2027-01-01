// RosPinyin - Simplified Chinese pinyin IME for ReactOS
// SPDX-License-Identifier: MIT
//
// U-mode (U1 / M6-F2) component-pinyin inverted index.
//
// Independent binary file "rospinyin-umode.dat" with its own magic "RPU1";
// DAT-FORMAT-V2 (status: freeze) is never touched. Built at build time by
// tools/umode/build_umode_dat.py from kfcd/chaizi (CC BY 3.0) + yi-bai/ids
// (MIT) + rospinyin.dat readings + tools/umode/radical_readings.txt.
//
// Layout (little-endian, mmap-friendly, all offsets absolute):
//   [Header 32B][SeqEntry * seq_count (16B)][RecEntry * rec_count (12B)][pool]
//   Header: magic(4) version(4)=1 flags(4)=0 seq_count(4) rec_count(4)
//           pool_size(4) seq_table_off(4)=32 rec_table_off(4)
//   SeqEntry: key_off(4) key_len(4) rec_off(4) rec_count(4)
//   RecEntry: codepoint(4) rank(4) tier(1) pad(3)
// SeqEntry rows are sorted by key bytes; every key starting with a query
// prefix forms one contiguous range, so lookup is a single lower_bound.

// status: candidate — U-mode component index; first version (U1/M6-F2), still evolving

#pragma once

#include <imfw/engine.hpp>
#include <imfw/code_table.hpp>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace rospinyin::umode {

// Convert a dat reading with an inline tone digit ("mi2ng", "ri4", "lv4")
// into a display annotation with a tone diacritic ("míng", "rì", "lǜ").
// Returns an empty string when the input has no usable letters.
std::string annotated_reading(const std::string& reading);

class UModeIndex {
public:
    // Parse and validate a whole file image. Returns nullptr on any bad
    // magic/version/offset/count/size so a corrupt file degrades silently.
    static std::shared_ptr<const UModeIndex> parse(std::string bytes);

    bool valid() const noexcept { return valid_; }
    std::uint32_t sequence_count() const noexcept { return seq_count_; }
    std::uint32_t record_count() const noexcept { return rec_count_; }

    // Verify the checked-in size + SHA-256 pin (rospinyin/umode_guard.hpp).
    // Platform loaders call this before parse(); synthetic host-test indices
    // use parse() directly and are intentionally exempt from the release pin.
    static bool verify_guard(const std::string& bytes);

    // True when `keys` (component pinyin syllables, without leading 'u') is a
    // prefix of at least one stored decomposition sequence.
    bool has_prefix(const std::vector<std::string>& keys) const;

    // True when `key` is a complete component reading (followed by a space
    // in at least one stored sequence), not merely a letter prefix. Used to
    // decide when a lone 'u' commits to U-mode instead of falling back to
    // ordinary pinyin (e.g. "usb" must never be intercepted).
    bool is_component_key(const std::string& key) const;

    // Look up candidates for `keys`, sorted by (rank, codepoint), deduped by
    // codepoint. `table` supplies the reading annotation; glyph_visible comes
    // from the record's tier (or the main table's tier when present).
    std::vector<imfw::Candidate> query(const std::vector<std::string>& keys,
                                       const imfw::CodeTable& table,
                                       std::size_t limit = 32) const;

private:
    std::string bytes_;
    std::uint32_t seq_count_ = 0;
    std::uint32_t rec_count_ = 0;
    std::uint32_t seq_off_ = 0;
    std::uint32_t rec_off_ = 0;
    std::uint32_t pool_off_ = 0;
    bool valid_ = false;

    // Binary-search the first SeqEntry whose key is >= prefix.
    std::uint32_t lower_bound(std::string_view prefix) const;
    std::string_view seq_key(std::uint32_t index) const;
};

// Platform-owned lazy loader: Win32 (<SystemDirectory>\rospinyin-umode.dat)
// and Haiku (per-user rospinyin/rospinyin-umode.dat) provide the strong
// implementation; host tests and Linux CI link the weak nullptr stub.
std::shared_ptr<const UModeIndex> load_umode_index();

}  // namespace rospinyin::umode
