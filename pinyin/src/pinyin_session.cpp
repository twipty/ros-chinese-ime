// RosPinyin - Simplified Chinese pinyin IME for ReactOS
// SPDX-License-Identifier: MIT

#include <rospinyin/pinyin_session.hpp>

#include <rospinyin/sentence_decode.hpp>
#include <rospinyin/umode_guard.hpp>

#include <algorithm>
#include <functional>
#include <map>
#include <set>

namespace rospinyin {

using imfw::Action;
using imfw::Candidate;
using imfw::Result;
using imfw::dat::kUnknownRank;

namespace {

// Mandarin syllables are at most six letters long (zhuang, chuang, shuang).
constexpr std::size_t kMaxSyllableLength = 6;

bool segment_part(const std::string& text, std::size_t position,
                  const imfw::CodeTable& table, std::vector<std::string>& out,
                  std::map<std::size_t, bool>& memo) {
    if (position == text.size()) return true;
    const auto cached = memo.find(position);
    if (cached != memo.end()) return cached->second;

    const std::size_t longest = std::min(kMaxSyllableLength,
                                         text.size() - position);
    for (std::size_t length = longest; length >= 1; --length) {
        const std::string part = text.substr(position, length);
        if (!table.is_code(part)) continue;

        out.push_back(part);
        if (segment_part(text, position + length, table, out, memo)) {
            memo[position] = true;
            return true;
        }
        out.pop_back();
    }

    memo[position] = false;
    return false;
}

bool is_typed_letter(char32_t cp) {
    return (cp >= U'a' && cp <= U'z') || (cp >= U'A' && cp <= U'Z');
}

// Continuous pinyin input must be accepted: "zhongguo" is [zhong][guo],
// and even the mid-word state "zhongg" is legal ([zhong] + prefix "g").
// Accept when the whole buffer is a prefix, or when some split leaves a
// valid prefix after one or more complete syllables.
//
// Apostrophes are hard syllable boundaries (see segment_syllables()). The
// CodeTable prefix set contains only letters, so a text with a quote can
// never be a prefix there; handle the boundary explicitly instead. The head
// before the quote must form complete syllables and the tail after it must
// remain extendable (empty is legal mid-typing, e.g. right after "xi'").
// Without this branch feed() rejects and drops the separator typed in
// "xi'an", silently degrading it to "xian".
bool can_extend(const std::string& text, const imfw::CodeTable& table) {
    // Empty table (release build with a missing/unreadable .dat): accept
    // every letter so the composition string stays alive and the user can
    // backspace out of it (decision 2026-11-19: show something honest at the
    // caret instead of silently swallowing keys; there are no candidates to
    // choose from, and Esc/Backspace are the exits). One table.is_code()
    // probe, no recursion — the table has no prefixes, so every branch below
    // would return false anyway.
    if (table.char_count() == 0) return true;

    if (table.is_prefix(text)) return true;

    const std::size_t apostrophe = text.find('\'');
    if (apostrophe != std::string::npos) {
        const std::string head = text.substr(0, apostrophe);
        const std::string tail = text.substr(apostrophe + 1);
        if (!head.empty() && !segment_syllables(head, table).empty() &&
            (tail.empty() || can_extend(tail, table))) {
            return true;
        }
    }

    for (std::size_t split = 1; split < text.size(); ++split) {
        if (table.is_prefix(text.substr(split)) &&
            !segment_syllables(text.substr(0, split), table).empty()) {
            return true;
        }
    }
    return false;
}

// The syllables that are *finished* in a buffer that may not be.
//
// One keystroke into a new syllable the buffer cannot be segmented as a whole:
// "nih" is [ni] plus the leading "h" of the next syllable, "zhongg" is [zhong]
// plus "g". can_extend() accepts those states (that is what makes continuous
// typing work), but segment_syllables() rejects them, so recompute() used to
// empty the candidate list and the candidate window blinked off for exactly one
// keystroke at every syllable boundary.
//
// The unfinished tail is deliberately not returned. There is nothing to offer
// for it yet, and leaving it out is what makes CompositionWindow draw it grey
// as a pending syllable (its segment loop treats the text past the last end as
// one more, non-active chunk).
std::vector<std::string> completed_syllables(const std::string& text,
                                             const imfw::CodeTable& table) {
    if (text.empty()) return {};

    // A whole-buffer segmentation is the historical behaviour and stays exact.
    std::vector<std::string> whole = segment_syllables(text, table);
    if (!whole.empty()) return whole;

    // A trailing apostrophe is a boundary the user just typed: everything
    // before it is complete by definition ("xi'" is [xi] plus a syllable that
    // has no letters yet, which is a legal mid-typing state).
    if (text.back() == '\'') {
        return segment_syllables(text.substr(0, text.size() - 1), table);
    }

    // Otherwise: the longest complete head whose tail is still a viable prefix.
    // Longest keeps the most already-typed syllables on screen and matches the
    // split can_extend() finds for the same buffer.
    for (std::size_t split = text.size() - 1; split > 0; --split) {
        if (!table.is_prefix(text.substr(split))) continue;
        std::vector<std::string> head =
            segment_syllables(text.substr(0, split), table);
        if (!head.empty()) return head;
    }
    return {};
}

}  // namespace

void PinyinSession::reset_learning() {
    pending_key_.clear();
    pending_text_.clear();
}

void PinyinSession::learn_commit(const std::u32string& text,
                                 std::size_t consumed) {
    if (user_ == nullptr || !sentence_ || consumed == 0 ||
        consumed > syllables_.size()) {
        return;
    }
    // Accumulate the (syllables -> chosen characters) pairs of one continuous
    // composition. jinxiedai converted one character at a time yields
    // "jin"+"xie"+"dai" -> "金蟹贷", observed as one word when it closes.
    for (std::size_t i = 0; i < consumed; ++i) pending_key_ += syllables_[i];
    pending_text_ += text;
}

std::vector<std::string> segment_syllables(const std::string& letters,
                                           const imfw::CodeTable& table) {
    if (letters.empty()) return {};

    // Apostrophes are hard syllable boundaries.
    std::vector<std::string> parts;
    std::size_t start = 0;
    while (true) {
        const std::size_t apostrophe = letters.find('\'', start);
        if (apostrophe == std::string::npos) {
            parts.push_back(letters.substr(start));
            break;
        }
        parts.push_back(letters.substr(start, apostrophe - start));
        start = apostrophe + 1;
    }

    std::vector<std::string> result;
    for (const auto& part : parts) {
        if (part.empty()) return {};
        std::vector<std::string> one;
        std::map<std::size_t, bool> memo;
        if (!segment_part(part, 0, table, one, memo)) return {};
        result.insert(result.end(), one.begin(), one.end());
    }
    return result;
}

// U1/M6-F2: split the text after the leading 'u' into known component-pinyin
// syllables, pruning by the index's prefix set at every step. Returns an empty
// vector when no segmentation leads to a legal U-mode sequence.
std::vector<std::string> PinyinSession::segment_u_keys(
    const std::string& body) const {
    // O4: the caps come from the generated guard header, the same constants
    // build_umode_dat.py enforced when it rejected over-long sequences, so
    // the segmenter and the data can never drift apart.
    if (umode_index_ == nullptr || body.empty() ||
        body.size() > umode::kUmodeMaxKeyBytes) {
        return {};
    }
    std::vector<std::string> keys;
    std::function<bool(std::size_t)> dfs = [&](std::size_t pos) -> bool {
        if (pos == body.size()) return !keys.empty() && umode_index_->has_prefix(keys);
        if (keys.size() >= umode::kUmodeMaxComponents) return false;
        const std::size_t longest = std::min<std::size_t>(6, body.size() - pos);
        for (std::size_t len = longest; len >= 1; --len) {
            std::string part = body.substr(pos, len);
            for (char& ch : part) {
                if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch - 'A' + 'a');
            }
            keys.push_back(part);
            if (umode_index_->has_prefix(keys) && dfs(pos + len)) return true;
            keys.pop_back();
        }
        return false;
    };
    if (dfs(0)) return keys;
    return {};
}

void PinyinSession::clear_u_mode() {
    u_mode_active_ = false;
    u_pending_ = false;
    u_mode_keys_.clear();
}

void PinyinSession::recompute_u_mode() {
    syllables_.clear();
    candidates_.clear();
    candidate_syllable_counts_.clear();
    if (!u_mode_active_ || umode_index_ == nullptr) return;
    u_mode_keys_ = segment_u_keys(composition_.size() > 1
                                      ? composition_.substr(1)
                                      : std::string{});
    if (u_mode_keys_.empty()) {
        clear_u_mode();
        return;
    }
    syllables_.push_back("u");
    syllables_.insert(syllables_.end(), u_mode_keys_.begin(), u_mode_keys_.end());
    candidates_ = umode_index_->query(u_mode_keys_, *table_, 32);
    candidate_syllable_counts_.assign(candidates_.size(), syllables_.size());
}

void PinyinSession::recompute() {
    if (u_mode_active_) {
        recompute_u_mode();
        return;
    }
    // Only finished syllables: "nih" keeps [ni] alive instead of clearing the
    // window until the next letter completes a syllable (see
    // completed_syllables()). Commit still erases exactly the first syllable,
    // so the unfinished tail survives a selection.
    syllables_ = completed_syllables(composition_, *table_);
    candidates_.clear();
    candidate_syllable_counts_.clear();
    if (syllables_.empty()) return;

    // M5 whole-sentence promotion. Three guards keep this from disturbing the
    // M2/M4 behaviour that existing callers rely on:
    //   1. sentence mode enabled (default off for legacy one-arg sessions);
    //   2. at least three syllables -- "zhongguo" stays a character path;
    //   3. the winning path is word-backed, so a character-only "sentence"
    //      cannot pre-empt the user's chance to build a word by self-learning.
    // The composition must also end exactly at a syllable boundary (no half-
    // typed tail), which completed_syllables() guarantees by construction.
    if (sentence_ && syllables_.size() >= 3) {
        const DecodedSentence decoded =
            decode_sentence(syllables_, *table_, user_);
        if (decoded.word_backed && !decoded.text.empty() &&
            decoded.syllable_count == syllables_.size()) {
            Candidate candidate;
            candidate.text = decoded.text;
            // Above the M4 word band (which tops out below 2,000,000).
            candidate.score = 3000000;
            candidate.glyph_visible = true;
            candidates_.push_back(std::move(candidate));
            candidate_syllable_counts_.push_back(syllables_.size());
        }
    }

    // M4: a whole-key word match outranks the single-character path. "nihao"
    // offers 你好 before 你; when the word is committed both syllables are
    // consumed instead of just the first. The optional lexicon dat is the
    // only source of these entries, so a bare installation keeps M2 behaviour.
    if (syllables_.size() >= 2) {
        std::string word_key;
        for (const auto& syllable : syllables_) word_key += syllable;
        for (const auto& word : table_->lookup_words(word_key)) {
            Candidate candidate;
            candidate.text = word.text;
            // Word scores sit above the character band (rank 1 stays best).
            candidate.score = word.rank == kUnknownRank
                                  ? 1000000
                                  : static_cast<int>(2000000u - word.rank);
            candidate.glyph_visible = (word.tier == 0);
            candidates_.push_back(std::move(candidate));
            candidate_syllable_counts_.push_back(word.syl_count);
        }
    }

    // Left to right: the candidate window offers the *first* syllable that has
    // not been converted yet. Typing "zhongguo" therefore shows 中 first; after
    // it is committed the composition shrinks to "guo" and 国 is offered. The
    // alternative (converting the last syllable first) reads right to left and
    // silently throws away everything typed before it.
    const auto entries = table_->lookup(syllables_.front());
    candidates_.reserve(candidates_.size() + entries.size());
    // Every entry is offered. Rank only orders the list (unknown rank scores
    // 0); it is never an admission gate. Visibility is decided by the dat's
    // tier bit and applied by the host according to [快]/[全]. The two axes
    // stay independent: a frequent character may still need an extra font,
    // and an unranked one may be perfectly drawable (mkdat gives those an
    // explicit low weight so they sort after the ranked ones).
    for (const auto& entry : entries) {
        Candidate candidate;
        candidate.text.assign(1, static_cast<char32_t>(entry.codepoint));
        // Higher is better. Rank 1 maps to 999999; unknown rank maps to 0.
        candidate.score = entry.rank == kUnknownRank
                              ? 0
                              : static_cast<int>(1000000u - entry.rank);
        // The dat's tier bit is a build-time fact; the engine only translates
        // its polarity (0 = bundled font covers it) into the host's predicate.
        candidate.glyph_visible = (entry.tier == 0);
        candidates_.push_back(std::move(candidate));
        candidate_syllable_counts_.push_back(1);
    }

    // DEF-013 (owner 2026-12-13): the three bands above can offer the same
    // text twice -- "jisuanji" gets 计算机 from the M5 sentence band (score
    // 3,000,000) and again from the M4 word band (1,999,999), because the
    // sentence band runs before the lexical lookup and nothing reconciled the
    // two. The popup never shows two different meanings for one row, so one
    // entry per text is the product rule. Keeping the FIRST occurrence also
    // keeps the higher score: the assembly order is descending by
    // construction (sentence > word > character).
    //
    // This is a de-duplication, not a re-rank: survivors keep their order and
    // their score, and the rest of the list is never re-sorted.
    std::set<std::u32string> seen;
    std::vector<Candidate> unique;
    unique.reserve(candidates_.size());
    std::vector<std::size_t> unique_counts;
    unique_counts.reserve(candidate_syllable_counts_.size());
    for (std::size_t i = 0; i < candidates_.size(); ++i) {
        if (!seen.insert(candidates_[i].text).second) continue;
        unique.push_back(std::move(candidates_[i]));
        // The syllable count must move with its candidate: commit_text() looks
        // it up by index, so a stale vector would consume the wrong number of
        // syllables and drop the typed remainder.
        unique_counts.push_back(candidate_syllable_counts_[i]);
    }
    candidates_ = std::move(unique);
    candidate_syllable_counts_ = std::move(unique_counts);
}

Result PinyinSession::commit(std::size_t index) {
    if (index >= candidates_.size()) return Result{};
    return commit_text(candidates_[index].text);
}

// Commit one syllable's character and keep whatever is left of the composition
// alive. zhongguo -> 中 + "guo" -> 国 gives 中国 in typed order; clearing the
// whole buffer after the first pick would have dropped "zhong" instead.
Result PinyinSession::commit_text(const std::u32string& text) {
    Result result;
    if (text.empty()) return result;
    result.action = Action::Commit;
    result.commit_text = text;

    // U-mode commits are shape lookups: clear the whole composition and never
    // feed the M5 self-learning window (K6 / AC4).
    if (u_mode_active_) {
        composition_.clear();
        raw_composition_.clear();
        candidates_.clear();
        candidate_syllable_counts_.clear();
        syllables_.clear();
        clear_u_mode();
        reset_learning();
        return result;
    }

    if (syllables_.empty()) {
        composition_.clear();
        raw_composition_.clear();
        reset_learning();
    } else {
        // Pick up how many syllables this candidate covers. Words from the
        // optional lexicon consume their whole key; characters consume one.
        std::size_t consumed = 1;
        for (std::size_t i = 0; i < candidates_.size(); ++i) {
            if (candidates_[i].text == text) {
                consumed = candidate_syllable_counts_[i];
                if (consumed == 0 || consumed > syllables_.size()) consumed = 1;
                break;
            }
        }
        learn_commit(text, consumed);
        // Walk the raw composition over `consumed` syllables so apostrophes
        // between them ("xi'an") are removed together with the letters.
        std::size_t cursor = 0;
        std::size_t letters = 0;
        std::size_t done = 0;
        while (cursor < composition_.size() && done < consumed) {
            if (composition_[cursor] == '\'') {
                ++cursor;
                continue;
            }
            ++cursor;
            ++letters;
            if (letters == syllables_[done].size()) {
                ++done;
                letters = 0;
            }
        }
        composition_.erase(0, cursor);
        // raw_composition_ is code-point-parallel to composition_ (one entry
        // per accepted letter/quote), so the same erase position applies.
        if (cursor <= raw_composition_.size()) raw_composition_.erase(0, cursor);
        else raw_composition_.clear();
        // A trailing separator would leave segmentation with a leading quote.
        while (!composition_.empty() && composition_[0] == '\'') {
            composition_.erase(0, 1);
            if (!raw_composition_.empty()) raw_composition_.erase(0, 1);
        }
    }

    if (composition_.empty()) {
        // One composition closed: fold the whole (syllables -> text) run into
        // the lexicon. The threshold (3) lives in UserLexicon::observe.
        if (user_ != nullptr && sentence_ && !pending_key_.empty()) {
            user_->observe(pending_key_, pending_text_);
        }
        reset_learning();
        raw_composition_.clear();
        candidates_.clear();
        candidate_syllable_counts_.clear();
        syllables_.clear();
        return result;
    }

    recompute();
    result.composition = composition_;
    result.candidates = candidates_;
    result.segments = syllables_;
    return result;
}

Result PinyinSession::feed(char32_t codepoint) {
    if (!active_) return Result{};

    if (is_typed_letter(codepoint) || codepoint == U'\'') {
        const char typed = static_cast<char>(
            codepoint >= U'A' && codepoint <= U'Z'
                ? codepoint - U'A' + U'a'
                : codepoint);
        if (u_mode_enabled_ && !umode_load_done_ && umode_index_ == nullptr &&
            composition_.empty() &&
            (codepoint == U'u' || codepoint == U'U')) {
            umode_load_done_ = true;
            umode_index_ = umode::load_umode_index();
        }
        const bool u_available = u_mode_enabled_ && umode_index_ != nullptr &&
                                 umode_index_->valid();

        if (u_mode_active_) {
            if (codepoint == U'\'') {
                return Result{Action::Absorb, composition_, candidates_, syllables_, {}};
            }
            composition_.push_back(typed);
            raw_composition_.push_back(codepoint);
            const std::string body = composition_.size() > 1
                                         ? composition_.substr(1)
                                         : std::string{};
            if (!body.empty() && !segment_u_keys(body).empty()) {
                recompute_u_mode();
                return Result{Action::Absorb, composition_, candidates_, syllables_, {}};
            }
            composition_.pop_back();
            raw_composition_.pop_back();
            return Result{Action::Absorb, composition_, candidates_, syllables_, {}};
        }

        // U-pending: a lone 'u' (which is not a legal pinyin syllable) is
        // absorbed into the composition so the guide key is not lost. Each
        // following letter is checked against the component index; the moment
        // a complete component reading appears we commit to U-mode. If the
        // sequence stops being a legal U prefix, the entire raw buffer is
        // replayed through the ordinary pinyin path so "usb"/"Uber" behave
        // byte-for-byte as before U-mode existed (no swallowed keys).
        if (u_available &&
            (u_pending_ || (composition_.empty() &&
                            (codepoint == U'u' || codepoint == U'U')))) {
            if (!u_pending_) {
                u_pending_ = true;
                composition_.push_back('u');
                raw_composition_.push_back(codepoint);
                candidates_.clear();
                syllables_.clear();
                return Result{Action::Absorb, composition_, {}, {}, {}};
            }
            composition_.push_back(typed);
            raw_composition_.push_back(codepoint);
            // O6: an apostrophe can never be part of a component reading. While
            // still pending it means "this is ordinary pinyin after all", so it
            // joins the replay below instead of leaving a stuck "u" behind.
            if (codepoint != U'\'') {
                const std::string body = composition_.size() > 1
                                             ? composition_.substr(1)
                                             : std::string{};
                const auto keys = segment_u_keys(body);
                if (!keys.empty() &&
                    umode_index_->is_component_key(keys.back())) {
                    u_pending_ = false;
                    u_mode_active_ = true;
                    recompute_u_mode();
                    return Result{Action::Absorb, composition_, candidates_,
                                  syllables_, {}};
                }
                if (!body.empty() && !keys.empty()) {
                    candidates_.clear();
                    syllables_.clear();
                    return Result{Action::Absorb, composition_, {}, {}, {}};
                }
            }
            // Not a U prefix: replay every raw code point through the normal
            // pinyin path, starting from a clean buffer.
            const std::u32string saved = raw_composition_;
            composition_.clear();
            raw_composition_.clear();
            candidates_.clear();
            candidate_syllable_counts_.clear();
            syllables_.clear();
            u_pending_ = false;
            for (char32_t cp : saved) {
                const char c = static_cast<char>(
                    cp >= U'A' && cp <= U'Z' ? cp - U'A' + U'a' : cp);
                composition_.push_back(c);
                raw_composition_.push_back(cp);
                if (!can_extend(composition_, *table_)) {
                    composition_.pop_back();
                    raw_composition_.pop_back();
                }
            }
            recompute();
            return Result{Action::Absorb, composition_, candidates_,
                          syllables_, {}};
        } else if (u_pending_) {
            u_pending_ = false;
        }

        composition_.push_back(typed);
        // Keep the code point exactly as typed in the parallel raw buffer.
        // S2 raw commit emits this, so case and separator must not be lost.
        raw_composition_.push_back(codepoint);
        // A partial prefix or a completed-syllable-plus-prefix is legal
        // input; only strings that can never become pinyin are rejected.
        if (!can_extend(composition_, *table_)) {
            composition_.pop_back();
            raw_composition_.pop_back();
            return Result{Action::Absorb, composition_, candidates_, syllables_, {}};
        }
        recompute();
        return Result{Action::Absorb, composition_, candidates_, syllables_, {}};
    }

    if (u_pending_) {
        u_pending_ = false;
    }

    if (codepoint == U' ') {
        return candidates_.empty() ? Result{} : commit(0);
    }

    if (codepoint >= U'1' && codepoint <= U'9') {
        const std::size_t index = static_cast<std::size_t>(codepoint - U'1');
        return index < candidates_.size() ? commit(index) : Result{};
    }

    if (codepoint == 0x1B) {  // Escape
        return cancel();
    }

    return Result{};
}

Result PinyinSession::backspace() {
    if (u_pending_) {
        u_pending_ = false;
        composition_.clear();
        raw_composition_.clear();
        candidates_.clear();
        candidate_syllable_counts_.clear();
        return Result{Action::Absorb, {}, {}, {}, {}};
    }
    if (composition_.empty()) return Result{};
    if (u_mode_active_) {
        composition_.pop_back();
        if (!raw_composition_.empty()) raw_composition_.pop_back();
        // Reaching the lone guide 'u' exits U mode without leaving a residue.
        if (composition_.size() <= 1) {
            composition_.clear();
            raw_composition_.clear();
            candidates_.clear();
            candidate_syllable_counts_.clear();
            syllables_.clear();
            clear_u_mode();
            reset_learning();
            return Result{Action::Absorb, {}, {}, {}, {}};
        }
        recompute_u_mode();
        return Result{Action::Absorb, composition_, candidates_, syllables_, {}};
    }
    composition_.pop_back();
    if (!raw_composition_.empty()) raw_composition_.pop_back();
    recompute();
    return Result{Action::Absorb, composition_, candidates_, syllables_, {}};
}

// S2: emit the typed original verbatim (uppercase, apostrophes, unfinished
// prefix -- everything) and clear every buffer. Unlike commit_text() this
// does not consult candidates at all, so it works even with an empty list.
Result PinyinSession::commit_raw() {
    if (raw_composition_.empty()) return Result{};
    Result result;
    result.action = Action::Commit;
    result.commit_text = raw_composition_;
    raw_composition_.clear();
    composition_.clear();
    candidates_.clear();
    candidate_syllable_counts_.clear();
    syllables_.clear();
    clear_u_mode();
    reset_learning();
    return result;
}

Result PinyinSession::cancel() {
    composition_.clear();
    raw_composition_.clear();
    candidates_.clear();
    candidate_syllable_counts_.clear();
    syllables_.clear();
    clear_u_mode();
    reset_learning();
    return Result{Action::Absorb, {}, {}, {}, {}};
}

void PinyinSession::on_select(bool selected) {
    active_ = selected;
    if (!selected) {
        composition_.clear();
        raw_composition_.clear();
        candidates_.clear();
        candidate_syllable_counts_.clear();
        syllables_.clear();
        clear_u_mode();
        reset_learning();
    }
}

}  // namespace rospinyin
