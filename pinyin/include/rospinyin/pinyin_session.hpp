// RosPinyin - Simplified Chinese pinyin IME for ReactOS
// SPDX-License-Identifier: MIT
//
// M2 single-character pinyin session. Implements the stable imfw::Engine
// contract; the framework host only has to translate keys and render Result.
//
// Typed letters are accumulated as canonical pinyin (lowercase, 'v' for the
// u-umlaut sound). An apostrophe is a hard syllable separator (xian / xi'an).
// Invalid pinyin prefixes are rejected rather than accumulating garbage.

// status: candidate — pinyin session; M5 sentence-boost path just changed (DEF-013 open)

#pragma once

#include <imfw/code_table.hpp>
#include <imfw/engine.hpp>
#include <rospinyin/umode_index.hpp>
#include <rospinyin/user_lexicon.hpp>

#include <cstddef>
#include <memory>
#include <string>
#include <vector>

namespace rospinyin {

// Longest-match-first segmentation with backtracking. Returns an empty vector
// when the string cannot be split entirely into known syllables.
std::vector<std::string> segment_syllables(const std::string& letters,
                                           const imfw::CodeTable& table);

// Convenience builder: add one reading to a table, deriving the lookup key
// with pinyin::syllable_of. Host tests and the built-in fallback table use
// this so neither needs to know the key derivation twice.
void add_reading(imfw::CodeTable& table, char32_t codepoint,
                 std::uint32_t rank, const std::string& reading);

class PinyinSession final : public imfw::Engine {
public:
    // Holds a shared reference: the owning PinyinScheme may rebuild its
    // table (reload_data) while old sessions from a previous generation
    // stay valid through the shared_ptr.
    //
    // M5: `user` is a non-owning view of the scheme-owned self-learning
    // lexicon (nullptr disables learning). `sentence` enables whole-sentence
    // candidates and defaults ON per S0 ("默认开"). Legacy one-arg call sites
    // keep their M2/M4 behaviour because the promotion guards require >=3
    // syllables and a word-backed path; the only affected legacy case,
    // "jisuanji", already offers the same text as its M4 word.
    explicit PinyinSession(
        std::shared_ptr<const imfw::CodeTable> table,
        UserLexicon* user = nullptr, bool sentence = true,
        std::shared_ptr<const umode::UModeIndex> umode_index = nullptr,
        bool u_mode_enabled = true)
        : table_(std::move(table)), user_(user), sentence_(sentence),
          umode_index_(std::move(umode_index)),
          u_mode_enabled_(u_mode_enabled) {}

    imfw::Result feed(char32_t codepoint) override;
    imfw::Result backspace() override;
    imfw::Result cancel() override;
    imfw::Result commit_text(const std::u32string& text) override;
    // Emit the exact code points typed (case and apostrophes preserved) and
    // clear both buffers. The canonical lowercase composition_ is only used
    // for pinyin segmentation; it must not leak case into the candidate path.
    imfw::Result commit_raw() override;
    void set_sentence_enabled(bool enabled) override { sentence_ = enabled; }
    void on_select(bool selected) override;

    const std::string& composition() const noexcept { return composition_; }
    const std::u32string& raw_composition() const noexcept {
        return raw_composition_;
    }
    const std::vector<imfw::Candidate>& candidates() const noexcept {
        return candidates_;
    }
    const std::vector<std::string>& syllables() const noexcept {
        return syllables_;
    }

private:
    void recompute();
    // U1/M6-F2: component-pinyin sub-state machine.
    void recompute_u_mode();
    void clear_u_mode();
    std::vector<std::string> segment_u_keys(const std::string& body) const;
    imfw::Result commit(std::size_t index);
    // M5: fold the just-committed (syllables -> text) pair into the pending
    // learning window; when the composition closes, observe the whole run.
    void learn_commit(const std::u32string& text, std::size_t consumed);
    void reset_learning();

    std::shared_ptr<const imfw::CodeTable> table_;
    UserLexicon* user_ = nullptr;
    bool sentence_ = false;
    // The current composition's committed run: "jinxiedai" -> "金蟹贷".
    std::string pending_key_;
    std::u32string pending_text_;
    std::string composition_;
    // Parallel to composition_: the code points as typed (uppercase and
    // apostrophes intact). Every buffer edit must update both.
    std::u32string raw_composition_;
    std::vector<imfw::Candidate> candidates_;
    // Parallel to candidates_: how many completed syllables each candidate
    // consumes when committed. Characters consume one; words consume their
    // whole key ("nihao" -> 你好 consumes ni + hao).
    std::vector<std::size_t> candidate_syllable_counts_;
    std::vector<std::string> syllables_;
    bool active_ = false;
    // U-mode: `u_pending_` remembers a lone 'u' without altering normal
    // pinyin behaviour (so "u", "usb", "Uber" are byte-for-byte unchanged);
    // `u_mode_active_` is set only when 'u' + valid component prefix lands.
    std::shared_ptr<const umode::UModeIndex> umode_index_;
    bool umode_load_done_ = false;
    bool u_mode_enabled_ = true;
    bool u_pending_ = false;
    bool u_mode_active_ = false;
    char32_t u_pending_raw_ = 0;
    std::vector<std::string> u_mode_keys_;
};

}  // namespace rospinyin
