// RosPinyin - Simplified Chinese pinyin IME for ReactOS
// SPDX-License-Identifier: MIT
//
// M5 self-learning user lexicon: a small, platform-independent container that
// counts "the user committed text T for key K" observations and promotes a
// pair into a real word after kPromoteThreshold observations.
//
// Deliberately pure logic: no Windows headers, no file I/O, no external
// dependency. Serialization turns the container into a portable text blob so
// the Win32 host can persist it and the host tests can round-trip it in memory.
// A damaged/truncated/oversized blob is rejected as a whole (never partially
// applied) so the caller keeps an empty lexicon and stays usable.

// status: candidate — user lexicon; DEF-004/005/006 were all fixed inside this contract

#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace rospinyin {

struct UserWord {
    std::string key;        // toneless syllable string, e.g. "jinxiedai"
    std::u32string text;    // promoted word, e.g. U"金蟹贷"
    std::uint32_t count = 0;
};

class UserLexicon {
public:
    static constexpr std::uint32_t kPromoteThreshold = 3;
    // AC4: refuse blobs that are clearly not ours. Keeps a corrupt file from
    // allocating unbounded memory or being applied half-way.
    static constexpr std::size_t kMaxBlobBytes = 4u * 1024u * 1024u;
    static constexpr std::size_t kMaxWords = 200000u;

    // Record one observation. Returns true when this observation promoted the
    // pair into a word (count crossed the threshold exactly).
    bool observe(const std::string& key, const std::u32string& text);

    // Promoted words for `key`, most observed first, key/text stable tie-break.
    std::vector<UserWord> lookup(const std::string& key) const;

    // Number of promoted words.
    std::size_t size() const noexcept { return promoted_; }

    // Portable text: one "count\tkey\tutf8-text" line per promoted word.
    std::string serialize() const;

    // Replace contents from a blob. Returns false (leaving *this unchanged)
    // on any malformed line, bad UTF-8, oversized input or duplicate key/text.
    bool deserialize(std::string_view data);

    void clear();

    // Optional persistence hook: called with serialize() whenever a word is
    // newly promoted. A plain function pointer (no std::function/heap) so the
    // IME PE stays dependency-free; the scheme binds it to save_user_lexicon.
    using SaveHook = void (*)(const std::string& blob);
    void set_save_hook(SaveHook hook) noexcept { save_hook_ = hook; }

private:
    struct Entry {
        std::string key;
        std::u32string text;
        std::uint32_t count = 0;
    };
    std::vector<Entry> entries_;
    std::size_t promoted_ = 0;
    SaveHook save_hook_ = nullptr;
};

// UTF-8 helpers used by serialize()/deserialize() and exposed so tests can
// build blobs without a second implementation. Strict: malformed sequences,
// overlong forms and surrogates are rejected.
bool utf8_encode(std::u32string_view text, std::string& out);
bool utf8_decode(std::string_view bytes, std::u32string& out);

}  // namespace rospinyin
