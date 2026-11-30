// RosPinyin - Simplified Chinese pinyin IME for ReactOS
// SPDX-License-Identifier: MIT

#include <rospinyin/user_lexicon.hpp>

#include <algorithm>
#include <cstdint>
#include <limits>

namespace rospinyin {
namespace {

bool valid_key(std::string_view key) {
    if (key.empty()) return false;
    for (const char ch : key) {
        if ((ch >= 'a' && ch <= 'z') || ch == '\'') continue;
        return false;
    }
    return true;
}

bool parse_u32(std::string_view text, std::uint32_t& out) {
    if (text.empty() || text.size() > 10) return false;
    std::uint64_t value = 0;
    for (const char ch : text) {
        if (ch < '0' || ch > '9') return false;
        value = value * 10u + static_cast<unsigned>(ch - '0');
        if (value > std::numeric_limits<std::uint32_t>::max()) return false;
    }
    out = static_cast<std::uint32_t>(value);
    return true;
}

}  // namespace

bool utf8_encode(std::u32string_view text, std::string& out) {
    out.clear();
    for (const char32_t cp : text) {
        if (cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) return false;
        if (cp <= 0x7F) {
            out.push_back(static_cast<char>(cp));
        } else if (cp <= 0x7FF) {
            out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else if (cp <= 0xFFFF) {
            out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else {
            out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        }
    }
    return true;
}

bool utf8_decode(std::string_view bytes, std::u32string& out) {
    out.clear();
    std::size_t i = 0;
    while (i < bytes.size()) {
        const auto lead = static_cast<unsigned char>(bytes[i]);
        char32_t cp = 0;
        std::size_t extra = 0;
        std::uint32_t min_cp = 0;
        if (lead <= 0x7F) {
            cp = lead;
        } else if ((lead & 0xE0) == 0xC0) {
            cp = lead & 0x1F;
            extra = 1;
            min_cp = 0x80;
        } else if ((lead & 0xF0) == 0xE0) {
            cp = lead & 0x0F;
            extra = 2;
            min_cp = 0x800;
        } else if ((lead & 0xF8) == 0xF0) {
            cp = lead & 0x07;
            extra = 3;
            min_cp = 0x10000;
        } else {
            return false;  // continuation byte as lead, or 5/6-byte form
        }
        if (i + extra >= bytes.size()) return false;
        for (std::size_t k = 1; k <= extra; ++k) {
            const auto cont = static_cast<unsigned char>(bytes[i + k]);
            if ((cont & 0xC0) != 0x80) return false;
            cp = (cp << 6) | (cont & 0x3F);
        }
        if (cp < min_cp || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) {
            return false;
        }
        out.push_back(cp);
        i += extra + 1;
    }
    return true;
}

bool UserLexicon::observe(const std::string& key, const std::u32string& text) {
    if (key.empty() || text.empty()) return false;
    for (auto& entry : entries_) {
        if (entry.key == key && entry.text == text) {
            if (entry.count == std::numeric_limits<std::uint32_t>::max()) {
                return false;
            }
            ++entry.count;
            const bool promoted_now = entry.count == kPromoteThreshold;
            if (promoted_now) ++promoted_;
            // P2-2: persistence is not a one-shot event at the threshold.
            // Every later observation of a promoted word changes its ranking
            // weight, so the hook must write the current blob every time;
            // otherwise a restart silently rolls the count back to 3.
            if (entry.count >= kPromoteThreshold && save_hook_ != nullptr) {
                save_hook_(serialize());
            }
            return promoted_now;
        }
    }
    if (entries_.size() >= kMaxWords) return false;
    entries_.push_back(Entry{key, text, 1});
    return false;
}

std::vector<UserWord> UserLexicon::lookup(const std::string& key) const {
    std::vector<UserWord> result;
    for (const auto& entry : entries_) {
        if (entry.key != key || entry.count < kPromoteThreshold) continue;
        result.push_back(UserWord{entry.key, entry.text, entry.count});
    }
    std::sort(result.begin(), result.end(), [](const UserWord& a,
                                               const UserWord& b) {
        if (a.count != b.count) return a.count > b.count;
        if (a.text != b.text) return a.text < b.text;
        return a.key < b.key;
    });
    return result;
}

void UserLexicon::clear() {
    entries_.clear();
    promoted_ = 0;
}

std::string UserLexicon::serialize() const {
    std::string out;
    std::string utf8;
    for (const auto& entry : entries_) {
        if (entry.count < kPromoteThreshold) continue;
        if (!utf8_encode(entry.text, utf8)) continue;
        out += std::to_string(entry.count);
        out.push_back('\t');
        out += entry.key;
        out.push_back('\t');
        out += utf8;
        out.push_back('\n');
    }
    return out;
}

bool UserLexicon::deserialize(std::string_view data) {
    if (data.size() > kMaxBlobBytes) return false;

    std::vector<Entry> parsed;
    std::size_t begin = 0;
    while (begin < data.size()) {
        const std::size_t newline = data.find('\n', begin);
        const std::size_t end =
            newline == std::string_view::npos ? data.size() : newline;
        const std::string_view line = data.substr(begin, end - begin);
        begin = newline == std::string_view::npos ? data.size() : newline + 1;
        if (line.empty()) continue;

        const std::size_t tab1 = line.find('\t');
        if (tab1 == std::string_view::npos) return false;
        const std::size_t tab2 = line.find('\t', tab1 + 1);
        if (tab2 == std::string_view::npos ||
            line.find('\t', tab2 + 1) != std::string_view::npos) {
            return false;
        }
        std::uint32_t count = 0;
        if (!parse_u32(line.substr(0, tab1), count) ||
            count < kPromoteThreshold) {
            return false;
        }
        const std::string_view key = line.substr(tab1 + 1, tab2 - tab1 - 1);
        if (!valid_key(key)) return false;
        std::u32string text;
        if (!utf8_decode(line.substr(tab2 + 1), text) || text.empty()) {
            return false;
        }
        const bool duplicate =
            std::any_of(parsed.begin(), parsed.end(), [&](const Entry& e) {
                return e.key == key && e.text == text;
            });
        if (duplicate) return false;
        if (parsed.size() >= kMaxWords) return false;
        parsed.push_back(Entry{std::string(key), std::move(text), count});
    }

    entries_ = std::move(parsed);
    promoted_ = entries_.size();
    return true;
}

}  // namespace rospinyin
