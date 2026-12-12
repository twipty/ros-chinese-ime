// RosPinyin - Simplified Chinese pinyin IME for ReactOS
// SPDX-License-Identifier: MIT
//
// M5 whole-sentence decoding: full-segmentation lattice + Viterbi scoring.
// Pure logic (no Windows headers, no I/O, no external dependency) so the whole
// thing is host-testable and stays out of the framework's common layer.
//
// Scoring is layered to match the S0 "分层覆盖" decision:
//   1. user lexicon (self-learned)   — highest, + count weight
//   2. M4 lexicon words              — middle
//   3. single characters (CharEntry.rank) — fallback, so cold start still
//      produces a sentence
// Every edge is scored per syllable, so a path of more, shorter words cannot
// win merely by having more edges: all complete paths cover the same syllables.

// status: candidate — Viterbi contract; the 3,000,000 boost is an implementation detail, not contract

#pragma once

#include <imfw/code_table.hpp>
#include <rospinyin/user_lexicon.hpp>

#include <cstddef>
#include <string>
#include <vector>

namespace rospinyin {

struct DecodedSentence {
    std::u32string text;
    std::size_t syllable_count = 0;
    int score = 0;
    // True when the winning path used at least one real word (M4 lexicon or
    // user lexicon) rather than only single characters. PinyinSession uses
    // this to avoid overriding the M2/M2 two-syllable character path with a
    // character-only "sentence" (which is not a sentence at all).
    bool word_backed = false;
};

// All ways to split `letters` entirely into known syllables. Longest syllable
// is at most six letters (zhuang/chuang/shuang). Empty when no split exists.
// This is the "全切分 lattice" half of M5 6.1.
std::vector<std::vector<std::string>> enumerate_segmentations(
    const std::string& letters, const imfw::CodeTable& table);

// Best sentence for an already-segmented syllable sequence. `user` may be
// null (cold start). Returns an empty DecodedSentence when the sequence is
// empty or no syllable has any entry.
DecodedSentence decode_sentence(const std::vector<std::string>& syllables,
                                const imfw::CodeTable& table,
                                const UserLexicon* user);

}  // namespace rospinyin
