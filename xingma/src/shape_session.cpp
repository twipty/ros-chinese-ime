// RosXingMa - shape-code IME for ReactOS
// SPDX-License-Identifier: MIT

#include <roxingma/shape_session.hpp>

#include <algorithm>
#include <cstdint>
#include <string_view>
#include <utility>

namespace roxingma {

using imfw::Action;
using imfw::Candidate;
using imfw::Result;

namespace {

// Strict UTF-8 decode. ShapeTable validates the string pool at load time, so
// a failure here can only be defensive; an invalid sequence yields an empty
// string rather than a half-converted candidate.
std::u32string decode_utf8(std::string_view bytes) {
    std::u32string out;
    out.reserve(bytes.size());
    std::size_t i = 0;
    while (i < bytes.size()) {
        const auto lead = static_cast<unsigned char>(bytes[i]);
        char32_t cp = 0;
        std::size_t extra = 0;
        if (lead < 0x80) {
            cp = lead;
        } else if ((lead & 0xE0) == 0xC0) {
            cp = lead & 0x1Fu;
            extra = 1;
        } else if ((lead & 0xF0) == 0xE0) {
            cp = lead & 0x0Fu;
            extra = 2;
        } else if ((lead & 0xF8) == 0xF0) {
            cp = lead & 0x07u;
            extra = 3;
        } else {
            return {};
        }
        if (i + extra >= bytes.size()) return {};
        for (std::size_t k = 1; k <= extra; ++k) {
            const auto cont = static_cast<unsigned char>(bytes[i + k]);
            if ((cont & 0xC0) != 0x80) return {};
            cp = (cp << 6) | (cont & 0x3Fu);
        }
        if ((extra == 1 && cp < 0x80) || (extra == 2 && cp < 0x800) ||
            (extra == 3 && cp < 0x10000) ||
            (cp >= 0xD800 && cp <= 0xDFFF) || cp > 0x10FFFF) {
            return {};
        }
        out.push_back(cp);
        i += extra + 1;
    }
    return out;
}

// Higher is better. Rank 1 maps to 999999, unknown rank to 0. Large ranks
// saturate to -1 instead of wrapping around into a high score (a 32-bit
// subtraction cast to int would make rank 0xFFFFFFFE outrank rank 1).
int score_for(std::uint32_t rank) noexcept {
    if (rank == shape_dat::kUnknownRank) return 0;
    if (rank >= 1000000u) return -1;
    return static_cast<int>(1000000u - rank);
}

Candidate make_candidate(std::string_view text, std::uint32_t rank,
                         std::uint8_t flags) {
    Candidate candidate;
    candidate.text = decode_utf8(text);
    candidate.score = score_for(rank);
    candidate.glyph_visible = (flags & shape_dat::kFlagTier) == 0;
    return candidate;
}

Result absorbed(const std::string& composition,
                const std::vector<Candidate>& candidates,
                const std::vector<std::string>& segments) {
    Result result;
    result.action = Action::Absorb;
    result.composition = composition;
    result.candidates = candidates;
    result.segments = segments;
    return result;
}

}  // namespace

ShapeSession::ShapeSession(const ShapeTable* table) noexcept
    : owner_(), table_(table) {}

ShapeSession::ShapeSession(std::shared_ptr<const ShapeTable> table) noexcept
    : owner_(std::move(table)), table_(owner_.get()) {}

bool ShapeSession::is_input_letter(char32_t cp) const noexcept {
    if (cp >= U'A' && cp <= U'Z') cp = cp - U'A' + U'a';
    if (cp < U'a' || cp > U'z') return false;
    if (!table_ || table_->empty()) return false;
    return table_->alphabet().find(static_cast<char>(cp)) != std::string::npos;
}

void ShapeSession::recompute() {
    candidates_.clear();
    segments_.clear();
    if (!table_ || table_->empty() || composition_.empty()) return;

    // Longest code with an exact match. A prefix with no exact candidates
    // falls back to the previous shorter match while the full typed code
    // stays visible in the composition (plan §5.1 rule 2).
    const std::size_t limit =
        std::min(composition_.size(), static_cast<std::size_t>(table_->max_code_len()));
    std::size_t matched = 0;
    for (std::size_t length = limit; length >= 1; --length) {
        const std::string_view prefix = std::string_view(composition_).substr(0, length);
        if (table_->is_word_code(prefix) || table_->is_code(prefix)) {
            matched = length;
            break;
        }
    }
    if (matched == 0) return;

    segments_.push_back(composition_.substr(0, matched));
    const std::string_view prefix = segments_.front();

    // Word candidates come first for the same code (pinyin M4 parity); both
    // kinds are filtered by the composition-only bit before being offered.
    const auto [words, word_count] = table_->lookup_words(prefix);
    const auto [entries, count] = table_->lookup(prefix);
    candidates_.reserve(word_count + count);
    for (std::size_t i = 0; i < word_count; ++i) {
        const auto& word = words[i];
        if (word.composition_only()) continue;
        candidates_.push_back(make_candidate(word.text, word.rank, word.flags));
    }
    for (std::size_t i = 0; i < count; ++i) {
        const auto& entry = entries[i];
        if (entry.composition_only()) continue;
        candidates_.push_back(make_candidate(entry.text, entry.rank, entry.flags));
    }
}

void ShapeSession::clear_state() noexcept {
    composition_.clear();
    candidates_.clear();
    segments_.clear();
}

Result ShapeSession::feed(char32_t codepoint) {
    if (!active_ || !is_input_letter(codepoint)) return Result{};

    // The host already decides which keys to consume via
    // ShapeScheme::input_char; letters outside the alphabet never reach here.
    // At max length the key is still absorbed (it must not leak into the
    // application), but the composition does not grow (plan §5.1 rule 1).
    if (composition_.size() >= table_->max_code_len()) {
        return absorbed(composition_, candidates_, segments_);
    }

    const auto typed = static_cast<char>(codepoint >= U'A' && codepoint <= U'Z'
                                            ? codepoint - U'A' + U'a'
                                            : codepoint);
    composition_.push_back(typed);
    recompute();

    // auto_commit counts *visible* candidates only: an extra-font entry
    // must never be silently committed into the document.
    if (table_->auto_commit() != 0) {
        const Candidate* only = nullptr;
        std::size_t visible = 0;
        for (const auto& candidate : candidates_) {
            if (!candidate.glyph_visible) continue;
            ++visible;
            only = &candidate;
            if (visible > 1) break;
        }
        const bool at_limit = composition_.size() >= table_->max_code_len();
        if (visible == 1 && only &&
            (table_->auto_commit() == 2 || (table_->auto_commit() == 1 && at_limit))) {
            Result result;
            result.action = Action::Commit;
            result.commit_text = only->text;
            clear_state();
            return result;
        }
    }

    return absorbed(composition_, candidates_, segments_);
}

Result ShapeSession::backspace() {
    if (!active_ || composition_.empty()) return Result{};
    composition_.pop_back();
    recompute();
    return absorbed(composition_, candidates_, segments_);
}

Result ShapeSession::cancel() {
    clear_state();
    return Result{Action::Absorb, {}, {}, {}, {}};
}

Result ShapeSession::commit_text(const std::u32string& text) {
    Result result;
    if (!active_ || text.empty()) return result;
    result.action = Action::Commit;
    result.commit_text = text;
    clear_state();
    return result;
}

Result ShapeSession::commit_raw() {
    if (!active_ || composition_.empty()) return Result{};
    Result result;
    result.action = Action::Commit;
    result.commit_text.assign(composition_.begin(), composition_.end());
    clear_state();
    return result;
}

void ShapeSession::on_select(bool selected) {
    active_ = selected;
    if (!selected) clear_state();
}

}  // namespace roxingma
