// RosXingMa - shape-code IME for ReactOS
// SPDX-License-Identifier: MIT
//
// Binary layout of shape.dat v2. Byte-for-byte identical skeleton to the
// framework's dat::Header/CharEntry/SylEntry/LexEntry/LexCode, but under the
// ROSSHDAT magic and with shape semantics in the reused slots.
//
// Authoritative spec: xingma/docs/glyph-tier/UNIFIED-DAT-FORMAT.md (frozen).
// This file is intentionally self-contained: xingma must not reach into
// framework/ through an include path (the framework is read-only to us), and
// the host-side unit tests build without any framework include directory.
// Any change here must be mirrored in the framework's dat_format.hpp only by
// the framework owner, never by xingma.
//
//   [Header 80B][Entry * entry_count 24B][Code * code_count 16B]
//   [LexEntry * lex_entry_count 24B][LexCode * lex_code_count 16B][pool]
//
// All offsets are absolute file offsets except pool offsets, which are
// relative to the start of the string pool. Little-endian, 32-bit fields,
// fixed-width records, no pointers: mmap-friendly and deterministic.

#pragma once

#include <cstddef>
#include <cstdint>

namespace roxingma {
namespace shape_dat {

// Shape product tag. A loader must reject any other magic, including the
// pinyin tag ROSPYDAT: reading a pinyin table as a shape table does not fail,
// it silently produces garbage (pool offset read as text, byte count as rank).
constexpr char kMagic[8] = {'R', 'O', 'S', 'S', 'H', 'D', 'A', 'T'};
constexpr std::uint32_t kVersion = 2;

// Rank sentinel: the entry exists but carries no frequency order. Legal at
// load time; sorting places it after all ranked entries.
constexpr std::uint32_t kUnknownRank = 0xFFFFFFFFu;

// Entry slot 5 flags. bit1 (tier) is the only bit shared with the pinyin
// product: 0 = bundled font can draw it, 1 = an extra font is required.
// bit0 is shape-only: composition-only entries (fcitx '^') are for building
// other characters and are never offered as direct candidates.
constexpr std::uint32_t kFlagTier = 0x00000002u;
constexpr std::uint32_t kFlagCompositionOnly = 0x00000001u;
constexpr std::uint32_t kShapeFlagsMask = kFlagTier | kFlagCompositionOnly;

struct Header {
    char magic[8];                  // must be ROSSHDAT
    std::uint32_t version;          // kVersion (2)
    std::uint32_t flags;            // reserved, must be 0
    std::uint32_t entry_count;      // single-char/code entries
    std::uint32_t code_count;       // codes
    std::uint32_t lex_entry_count;  // word entries; 0 = no word table
    std::uint32_t lex_code_count;   // word keys
    std::uint32_t entry_table_off;  // must be 80
    std::uint32_t code_table_off;   // entry_table_off + entry_count * entry_size
    std::uint32_t lex_entry_table_off;  // code_table_off + code_count * code_size
    std::uint32_t lex_code_table_off;   // lex_entry_table_off + lex_entry_count * entry_size
    std::uint32_t pool_off;             // lex_code_table_off + lex_code_count * code_size
    std::uint32_t pool_size;            // pool_off + pool_size <= file size
    std::uint32_t name_off;         // pool offset: display name, empty string illegal
    std::uint32_t alphabet_off;     // pool offset: code alphabet
    std::uint32_t source_off;       // pool offset: source fingerprint, 0 = none
    std::uint32_t entry_size;       // must be 24
    std::uint32_t code_size;        // must be 16
    std::uint8_t max_code_len;      // 1..8
    std::uint8_t auto_commit;       // 0/1/2 (Q6: 2 is an explicit escape hatch)
    std::uint8_t reserved[2];       // must be 0
};

// 24 bytes: six 4-byte slots. Slot 1 (rank) and slot 5 (flags) share the same
// offsets with the pinyin product so common filtering code needs no magic
// branch; the other slots are shape-specific.
struct Entry {
    std::uint32_t text_off;    // slot 0: pool offset, UTF-8 text
    std::uint32_t rank;        // slot 1: smaller sorts first; kUnknownRank last
    std::uint32_t text_len;    // slot 2: byte length of the UTF-8 text
    std::uint32_t entry_type;  // slot 3: 0 = single char, 1 = word
    std::uint32_t reserved;    // slot 4: must be 0
    std::uint32_t flags;       // slot 5: bit0 composition-only, bit1 tier
};

// 16 bytes. A code key is a lowercase letter string from the dat's alphabet.
struct Code {
    std::uint32_t code_off;    // slot 0: pool offset, code string
    std::uint32_t first_entry; // slot 1: first Entry index (contiguous run)
    std::uint32_t entry_count; // slot 2: run length
    std::uint32_t flags;       // slot 3: bit0-4 short-code marks; other bits 0
};

// Word table records reuse Entry/Code widths but not their meaning. The
// shape product's first release does not use words (both counts 0), yet the
// loader validates a declared word table so a corrupt one fails at load time.
struct LexEntry {
    std::uint32_t text_off;    // slot 0: pool offset, UTF-8 word, non-empty
    std::uint32_t rank;        // slot 1: same rank rules as Entry
    std::uint32_t text_len;    // slot 2: shape reads this as byte length (>=2 chars)
    std::uint32_t reserved_a;  // slot 3: must be 0 (pinyin: reading_off)
    std::uint32_t reserved_b;  // slot 4: must be 0
    std::uint32_t flags;       // slot 5: tier bit shared, others shape-masked
};

struct LexCode {
    std::uint32_t key_off;     // slot 0: pool offset, code string
    std::uint32_t first_entry; // slot 1: first LexEntry index
    std::uint32_t entry_count; // slot 2: run length
    std::uint32_t flags;       // slot 3: must be 0
};

static_assert(sizeof(Header) == 80, "shape_dat::Header must be 80 bytes");
static_assert(sizeof(Entry) == 24, "shape_dat::Entry must be 24 bytes");
static_assert(sizeof(Code) == 16, "shape_dat::Code must be 16 bytes");
static_assert(sizeof(LexEntry) == 24, "shape_dat::LexEntry must be 24 bytes");
static_assert(sizeof(LexCode) == 16, "shape_dat::LexCode must be 16 bytes");
static_assert(sizeof(Entry) == sizeof(LexEntry),
              "char and word records share the header's entry_size");
static_assert(sizeof(Code) == sizeof(LexCode),
              "code and word-key records share the header's code_size");

constexpr std::size_t kHeaderSize = sizeof(Header);
constexpr std::size_t kEntrySize = sizeof(Entry);
constexpr std::size_t kCodeSize = sizeof(Code);

}  // namespace shape_dat
}  // namespace roxingma
