// RosPinyin - Simplified Chinese pinyin IME for ReactOS
// SPDX-License-Identifier: MIT

#include <rospinyin/sentence_decode.hpp>

#include <imfw/dat_format.hpp>

#include <algorithm>
#include <limits>
#include <string>
#include <vector>

namespace rospinyin {
namespace {

using imfw::dat::kUnknownRank;

constexpr std::size_t kMaxSyllableLength = 6;
// M4 words in the shipped lexicon rarely exceed four syllables; the bound
// keeps the Viterbi inner loop small without excluding normal words.
constexpr std::size_t kMaxWordSyllables = 6;

// Per-syllable layer bases. Higher wins. A word costs fewer edges than the
// characters it replaces, so the score is expressed *per syllable* and
// multiplied by the span; otherwise more edges would always win.
constexpr long long kUserBase = 3000000LL;
constexpr long long kWordBase = 2000000LL;
constexpr long long kCharBase = 1000000LL;
// P2-3: the self-learned layer stays above M4 words by design (S0 分层覆盖),
// but a single word must not accumulate unbounded weight from repeated choices.
// Saturating the count contribution keeps long M4 paths competitive.
constexpr std::uint32_t kUserCountCap = 100;

long long rank_bonus(std::uint32_t rank) {
    if (rank == kUnknownRank || rank >= 100000u) return 0;
    return static_cast<long long>(100000u - rank);
}

void enumerate_from(const std::string& letters, std::size_t position,
                    const imfw::CodeTable& table,
                    std::vector<std::string>& current,
                    std::vector<std::vector<std::string>>& out) {
    if (position == letters.size()) {
        out.push_back(current);
        return;
    }
    const std::size_t longest =
        std::min(kMaxSyllableLength, letters.size() - position);
    for (std::size_t length = longest; length >= 1; --length) {
        const std::string part = letters.substr(position, length);
        if (!table.is_code(part)) continue;
        current.push_back(part);
        enumerate_from(letters, position + length, table, current, out);
        current.pop_back();
    }
}

}  // namespace

std::vector<std::vector<std::string>> enumerate_segmentations(
    const std::string& letters, const imfw::CodeTable& table) {
    std::vector<std::vector<std::string>> out;
    if (letters.empty()) return out;
    std::vector<std::string> current;
    enumerate_from(letters, 0, table, current, out);
    return out;
}

DecodedSentence decode_sentence(const std::vector<std::string>& syllables,
                                const imfw::CodeTable& table,
                                const UserLexicon* user) {
    DecodedSentence result;
    if (syllables.empty()) return result;

    const std::size_t n = syllables.size();
    constexpr long long kNegInf = std::numeric_limits<long long>::min() / 4;
    std::vector<long long> best(n + 1, kNegInf);
    // For each position: the predecessor and the text that got us there.
    std::vector<std::size_t> prev(n + 1, 0);
    std::vector<std::u32string> path(n + 1);
    // Whether the best path to each position used a real word (not a char).
    std::vector<bool> backed(n + 1, false);
    best[0] = 0;

    for (std::size_t i = 0; i < n; ++i) {
        if (best[i] == kNegInf) continue;
        for (std::size_t span = 1; span <= kMaxWordSyllables && i + span <= n;
             ++span) {
            const std::size_t j = i + span;
            std::string key;
            for (std::size_t k = i; k < j; ++k) key += syllables[k];
            const auto weight = static_cast<long long>(span);

            // Layer 1: user lexicon (self-learned). Highest priority.
            if (user != nullptr) {
                for (const auto& word : user->lookup(key)) {
                    const std::uint32_t weight_count =
                        std::min(word.count, kUserCountCap);
                    const long long score =
                        kUserBase + static_cast<long long>(weight_count) * 1000;
                    const long long total = best[i] + score * weight;
                    if (total > best[j]) {
                        best[j] = total;
                        prev[j] = i;
                        path[j] = path[i] + word.text;
                        backed[j] = true;
                    }
                }
            }

            // Layer 2: M4 lexicon words.
            for (const auto& word : table.lookup_words(key)) {
                const long long score = kWordBase + rank_bonus(word.rank);
                const long long total = best[i] + score * weight;
                if (total > best[j]) {
                    best[j] = total;
                    prev[j] = i;
                    path[j] = path[i] + word.text;
                    backed[j] = true;
                }
            }

            // Layer 3: single characters, only for a one-syllable span.
            // Every entry is offered; rank decides which one Viterbi keeps.
            if (span == 1) {
                for (const auto& entry : table.lookup(key)) {
                    const long long score = kCharBase + rank_bonus(entry.rank);
                    const long long total = best[i] + score;
                    if (total > best[j]) {
                        best[j] = total;
                        prev[j] = i;
                        path[j] = path[i];
                        path[j].push_back(static_cast<char32_t>(entry.codepoint));
                        // A character edge contributes no word backing; if the
                        // predecessor was word-backed, carry that forward.
                        backed[j] = backed[i];
                    }
                }
            }
        }
    }

    if (best[n] == kNegInf) return result;
    result.text = path[n];
    result.word_backed = backed[n];
    result.syllable_count = n;
    result.score = static_cast<int>(best[n] > std::numeric_limits<int>::max()
                                        ? std::numeric_limits<int>::max()
                                        : best[n]);
    return result;
}

}  // namespace rospinyin
