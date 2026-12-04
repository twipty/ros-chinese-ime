// RosPinyin - Simplified Chinese pinyin IME for ReactOS
// SPDX-License-Identifier: MIT

#include <imfw/candidate_pager.hpp>

namespace imfw {

bool CandidatePager::set_page_size(std::size_t size) noexcept {
    if (size != 3 && size != 5 && size != 9) return false;
    page_size_ = size;
    // A previously valid page index may no longer exist under the new size;
    // clamp it so page_begin()/select() stay in range.
    if (page_ >= page_count()) page_ = page_count() == 0 ? 0 : page_count() - 1;
    return true;
}

void CandidatePager::reset(std::vector<Candidate> candidates) {
    candidates_ = std::move(candidates);
    page_ = 0;
}

void CandidatePager::replace(std::vector<Candidate> candidates) {
    candidates_ = std::move(candidates);
    // Keep the user's page when the new list still has it. Clamping (instead
    // of keeping an out-of-range index) matters: a shorter candidate list can
    // make page_begin() invalid, and silently wrapping to page 1 was the bug
    // this method exists to remove.
    if (page_ >= page_count()) page_ = page_count() == 0 ? 0 : page_count() - 1;
}

std::size_t CandidatePager::page_count() const noexcept {
    if (candidates_.empty()) return 0;
    return (candidates_.size() + page_size_ - 1) / page_size_;
}

bool CandidatePager::next_page() noexcept {
    if (page_ + 1 >= page_count()) return false;
    ++page_;
    return true;
}

bool CandidatePager::prev_page() noexcept {
    if (page_ == 0) return false;
    --page_;
    return true;
}

const Candidate* CandidatePager::select(std::size_t digit) const noexcept {
    if (digit >= page_size_) return nullptr;
    const std::size_t index = page_ * page_size_ + digit;
    if (index >= candidates_.size()) return nullptr;
    return &candidates_[index];
}

const Candidate* CandidatePager::page_begin() const noexcept {
    if (candidates_.empty()) return nullptr;
    return &candidates_[page_ * page_size_];
}

std::size_t CandidatePager::page_size() const noexcept {
    if (candidates_.empty()) return 0;
    const std::size_t begin = page_ * page_size_;
    const std::size_t remaining = candidates_.size() - begin;
    return remaining < page_size_ ? remaining : page_size_;
}

}  // namespace imfw
