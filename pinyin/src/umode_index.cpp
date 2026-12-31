// RosPinyin - Simplified Chinese pinyin IME for ReactOS
// SPDX-License-Identifier: MIT
//
// Platform-independent U-mode index parser and prefix query.

#include <rospinyin/umode_index.hpp>

#include <rospinyin/pinyin.hpp>  // dat::kUnknownRank
#include <tools/umode/umode_guard.hpp>

#include <algorithm>
#include <array>
#include <cstring>
#include <map>
#include <set>

namespace rospinyin::umode {
namespace {

constexpr char kMagic[4] = {'R', 'P', 'U', '1'};
constexpr std::uint32_t kVersion = 1;
constexpr std::uint32_t kHeaderSize = 32;
constexpr std::uint32_t kSeqSize = 16;
constexpr std::uint32_t kRecSize = 12;

std::uint32_t u32(const std::string& bytes, std::size_t off) {
    const auto* p = reinterpret_cast<const unsigned char*>(bytes.data() + off);
    return static_cast<std::uint32_t>(p[0]) |
           (static_cast<std::uint32_t>(p[1]) << 8) |
           (static_cast<std::uint32_t>(p[2]) << 16) |
           (static_cast<std::uint32_t>(p[3]) << 24);
}

std::uint32_t read_rec_cp(const std::string& bytes, std::size_t off) {
    return u32(bytes, off);
}
std::uint32_t read_rec_rank(const std::string& bytes, std::size_t off) {
    return u32(bytes, off + 4);
}
std::uint8_t read_rec_tier(const std::string& bytes, std::size_t off) {
    return static_cast<std::uint8_t>(bytes[off + 8]);
}

bool is_tone_digit(char ch) { return ch >= '1' && ch <= '5'; }

// Place the tone mark following standard Hanyu Pinyin rules: a > o > e > iu/u > i.
std::string apply_tone(std::string syllable, int tone) {
    if (tone < 1 || tone > 4) return syllable;
    static constexpr const char* kMarks[5][7] = {
        {"a", "ā", "á", "ǎ", "à", nullptr, nullptr},
        {"e", "ē", "é", "ě", "è", nullptr, nullptr},
        {"i", "ī", "í", "ǐ", "ì", nullptr, nullptr},
        {"o", "ō", "ó", "ǒ", "ò", nullptr, nullptr},
        {"u", "ū", "ú", "ǔ", "ù", nullptr, nullptr},
    };
    static constexpr const char* kUmlaut[5] = {"ü", "ǖ", "ǘ", "ǚ", "ǜ"};
    std::size_t pos = std::string::npos;
    for (std::size_t i = 0; i < syllable.size(); ++i) {
        if (syllable[i] == 'a') { pos = i; break; }
    }
    if (pos == std::string::npos) {
        for (std::size_t i = 0; i < syllable.size(); ++i) {
            if (syllable[i] == 'o' || syllable[i] == 'e') { pos = i; break; }
        }
    }
    if (pos == std::string::npos) {
        // "iu" marks u; "ui" marks i; otherwise the single vowel.
        const auto iu = syllable.find("iu");
        const auto ui = syllable.find("ui");
        if (iu != std::string::npos) pos = iu + 1;
        else if (ui != std::string::npos) pos = ui + 1;
        else {
            for (std::size_t i = 0; i < syllable.size(); ++i) {
                if (syllable[i] == 'u' || syllable[i] == 'i' ||
                    syllable[i] == 'v') {
                    pos = i;
                    break;
                }
            }
        }
    }
    if (pos == std::string::npos) return syllable;
    if (syllable[pos] == 'v') {
        syllable.replace(pos, 1, kUmlaut[tone]);
        return syllable;
    }
    const char ch = syllable[pos];
    for (int v = 0; v < 5; ++v) {
        if (kMarks[v][0][0] == ch) {
            syllable.replace(pos, 1, kMarks[v][tone]);
            break;
        }
    }
    return syllable;
}

// Minimal SHA-256 (FIPS 180-4) for the release data pin. Pure C++17, no OS
// dependency; ~1 KB of generated data takes well under a millisecond.
class Sha256 {
public:
    Sha256() {
        static constexpr std::uint32_t k[64] = {
            0x428a2f98u,0x71374491u,0xb5c0fbcfu,0xe9b5dba5u,0x3956c25bu,0x59f111f1u,0x923f82a4u,0xab1c5ed5u,
            0xd807aa98u,0x12835b01u,0x243185beu,0x550c7dc3u,0x72be5d74u,0x80deb1feu,0x9bdc06a7u,0xc19bf174u,
            0xe49b69c1u,0xefbe4786u,0x0fc19dc6u,0x240ca1ccu,0x2de92c6fu,0x4a7484aau,0x5cb0a9dcu,0x76f988dau,
            0x983e5152u,0xa831c66du,0xb00327c8u,0xbf597fc7u,0xc6e00bf3u,0xd5a79147u,0x06ca6351u,0x14292967u,
            0x27b70a85u,0x2e1b2138u,0x4d2c6dfcu,0x53380d13u,0x650a7354u,0x766a0abbu,0x81c2c92eu,0x92722c85u,
            0xa2bfe8a1u,0xa81a664bu,0xc24b8b70u,0xc76c51a3u,0xd192e819u,0xd6990624u,0xf40e3585u,0x106aa070u,
            0x19a4c116u,0x1e376c08u,0x2748774cu,0x34b0bcb5u,0x391c0cb3u,0x4ed8aa4au,0x5b9cca4fu,0x682e6ff3u,
            0x748f82eeu,0x78a5636fu,0x84c87814u,0x8cc70208u,0x90befffau,0xa4506cebu,0xbef9a3f7u,0xc67178f2u};
        std::copy(k, k + 64, k_.begin());
        h_ = {0x6a09e667u,0xbb67ae85u,0x3c6ef372u,0xa54ff53au,
              0x510e527fu,0x9b05688cu,0x1f83d9abu,0x5be0cd19u};
    }
    void update(const unsigned char* data, std::size_t len) {
        for (std::size_t i = 0; i < len; ++i) {
            buf_[buf_len_++] = data[i];
            total_ += 8;
            if (buf_len_ == 64) compress();
        }
    }
    std::string hex() {
        const std::uint64_t bit_len = total_;
        unsigned char pad = 0x80;
        update(&pad, 1);
        pad = 0;
        while (buf_len_ != 56) update(&pad, 1);
        unsigned char len_bytes[8];
        for (int i = 0; i < 8; ++i) {
            len_bytes[7 - i] = static_cast<unsigned char>(bit_len >> (8 * i));
        }
        update(len_bytes, 8);
        static constexpr char kDigits[] = "0123456789abcdef";
        std::string out;
        out.reserve(64);
        for (std::uint32_t word : h_) {
            for (int i = 7; i >= 0; --i) {
                out.push_back(kDigits[(word >> (4 * i)) & 0xFu]);
            }
        }
        return out;
    }

private:
    static std::uint32_t rotr(std::uint32_t x, unsigned n) {
        return (x >> n) | (x << (32 - n));
    }
    void compress() {
        std::uint32_t w[64];
        for (int i = 0; i < 16; ++i) {
            const std::size_t o = i * 4;
            w[i] = (static_cast<std::uint32_t>(buf_[o]) << 24) |
                   (static_cast<std::uint32_t>(buf_[o + 1]) << 16) |
                   (static_cast<std::uint32_t>(buf_[o + 2]) << 8) |
                   static_cast<std::uint32_t>(buf_[o + 3]);
        }
        for (int i = 16; i < 64; ++i) {
            const std::uint32_t s0 = rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
            const std::uint32_t s1 = rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
            w[i] = w[i - 16] + s0 + w[i - 7] + s1;
        }
        std::uint32_t a = h_[0], b = h_[1], c = h_[2], d = h_[3];
        std::uint32_t e = h_[4], f = h_[5], g = h_[6], h = h_[7];
        for (int i = 0; i < 64; ++i) {
            const std::uint32_t S1 = rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25);
            const std::uint32_t ch = (e & f) ^ (~e & g);
            const std::uint32_t t1 = h + S1 + ch + k_[i] + w[i];
            const std::uint32_t S0 = rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22);
            const std::uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
            const std::uint32_t t2 = S0 + maj;
            h = g; g = f; f = e; e = d + t1;
            d = c; c = b; b = a; a = t1 + t2;
        }
        h_[0] += a; h_[1] += b; h_[2] += c; h_[3] += d;
        h_[4] += e; h_[5] += f; h_[6] += g; h_[7] += h;
        buf_len_ = 0;
    }
    std::array<std::uint32_t, 64> k_{};
    std::array<std::uint32_t, 8> h_{};
    std::array<unsigned char, 64> buf_{};
    std::size_t buf_len_ = 0;
    std::uint64_t total_ = 0;
};

}  // namespace

bool UModeIndex::verify_guard(const std::string& bytes) {
    if (bytes.size() != rospinyin::umode::kUmodeSize) return false;
    Sha256 sha;
    sha.update(reinterpret_cast<const unsigned char*>(bytes.data()), bytes.size());
    return sha.hex() == rospinyin::umode::kUmodeSha256;
}

std::string annotated_reading(const std::string& reading) {
    int tone = 0;
    std::string clean;
    clean.reserve(reading.size());
    for (char ch : reading) {
        if (is_tone_digit(ch)) {
            tone = ch - '0';
        } else if (ch >= 'a' && ch <= 'z') {
            clean.push_back(ch);
        }
    }
    if (clean.empty()) return {};
    return apply_tone(std::move(clean), tone);
}

std::shared_ptr<const UModeIndex> UModeIndex::parse(std::string bytes) {
    if (bytes.size() < kHeaderSize) return nullptr;
    if (std::memcmp(bytes.data(), kMagic, 4) != 0) return nullptr;
    if (u32(bytes, 4) != kVersion || u32(bytes, 8) != 0) return nullptr;

    auto index = std::make_shared<UModeIndex>();
    index->bytes_ = std::move(bytes);
    const std::string& b = index->bytes_;
    index->seq_count_ = u32(b, 12);
    index->rec_count_ = u32(b, 16);
    const std::uint32_t pool_size = u32(b, 20);
    index->seq_off_ = u32(b, 24);
    index->rec_off_ = u32(b, 28);
    const std::uint64_t seq_end =
        static_cast<std::uint64_t>(index->seq_off_) +
        static_cast<std::uint64_t>(index->seq_count_) * kSeqSize;
    const std::uint64_t rec_end =
        static_cast<std::uint64_t>(index->rec_off_) +
        static_cast<std::uint64_t>(index->rec_count_) * kRecSize;
    index->pool_off_ = static_cast<std::uint32_t>(rec_end);
    if (index->seq_off_ != kHeaderSize || seq_end != index->rec_off_ ||
        rec_end + pool_size != b.size()) {
        return nullptr;
    }
    // Validate every pool offset/length and record range up front so a corrupt
    // table can never cause an out-of-bounds read during typing.
    for (std::uint32_t i = 0; i < index->seq_count_; ++i) {
        const std::size_t off = index->seq_off_ + i * kSeqSize;
        const std::uint32_t key_off = u32(b, off);
        const std::uint32_t key_len = u32(b, off + 4);
        const std::uint32_t rec_off = u32(b, off + 8);
        const std::uint32_t rec_cnt = u32(b, off + 12);
        if (static_cast<std::uint64_t>(key_off) + key_len >= pool_size ||
            static_cast<std::uint64_t>(rec_off) + rec_cnt > index->rec_count_ ||
            b[index->pool_off_ + key_off + key_len] != '\0') {
            return nullptr;
        }
    }
    index->valid_ = true;
    return index;
}

std::string_view UModeIndex::seq_key(std::uint32_t index) const {
    const std::size_t off = seq_off_ + index * kSeqSize;
    const std::uint32_t key_off = u32(bytes_, off);
    const std::uint32_t key_len = u32(bytes_, off + 4);
    return std::string_view(bytes_.data() + pool_off_ + key_off, key_len);
}

std::uint32_t UModeIndex::lower_bound(std::string_view prefix) const {
    std::uint32_t lo = 0, hi = seq_count_;
    while (lo < hi) {
        const std::uint32_t mid = lo + (hi - lo) / 2;
        if (seq_key(mid) < prefix) lo = mid + 1;
        else hi = mid;
    }
    return lo;
}

bool UModeIndex::has_prefix(const std::vector<std::string>& keys) const {
    if (!valid_ || keys.empty()) return false;
    std::string prefix;
    for (const auto& key : keys) {
        if (!prefix.empty()) prefix.push_back(' ');
        prefix += key;
    }
    const std::uint32_t first = lower_bound(prefix);
    return first < seq_count_ && seq_key(first).substr(0, prefix.size()) == prefix;
}

bool UModeIndex::is_component_key(const std::string& key) const {
    if (!valid_ || key.empty()) return false;
    const std::string padded = key + ' ';
    const std::uint32_t first = lower_bound(padded);
    return first < seq_count_ &&
           seq_key(first).substr(0, padded.size()) == padded;
}

std::vector<imfw::Candidate> UModeIndex::query(
    const std::vector<std::string>& keys, const imfw::CodeTable& table,
    std::size_t limit) const {
    std::vector<imfw::Candidate> out;
    if (!valid_ || keys.empty()) return out;
    std::string prefix;
    for (const auto& key : keys) {
        if (!prefix.empty()) prefix.push_back(' ');
        prefix += key;
    }
    struct Hit {
        char32_t cp;
        std::uint32_t rank;
        std::uint8_t tier;
    };
    std::map<char32_t, Hit> best;
    for (std::uint32_t i = lower_bound(prefix); i < seq_count_; ++i) {
        const std::string_view key = seq_key(i);
        if (key.substr(0, prefix.size()) != prefix) break;
        const std::size_t seq_off = seq_off_ + i * kSeqSize;
        const std::uint32_t rec_off = u32(bytes_, seq_off + 8);
        const std::uint32_t rec_cnt = u32(bytes_, seq_off + 12);
        for (std::uint32_t j = 0; j < rec_cnt; ++j) {
            const std::size_t ro = rec_off_ + (rec_off + j) * kRecSize;
            const Hit hit{read_rec_cp(bytes_, ro), read_rec_rank(bytes_, ro),
                          read_rec_tier(bytes_, ro)};
            const auto it = best.find(hit.cp);
            if (it == best.end() || hit.rank < it->second.rank) {
                best[hit.cp] = hit;
            }
        }
    }
    std::vector<Hit> ordered;
    ordered.reserve(best.size());
    for (const auto& kv : best) ordered.push_back(kv.second);
    std::sort(ordered.begin(), ordered.end(), [](const Hit& a, const Hit& b) {
        if (a.rank != b.rank) return a.rank < b.rank;
        return a.cp < b.cp;
    });
    if (ordered.size() > limit) ordered.resize(limit);
    for (const Hit& hit : ordered) {
        imfw::Candidate candidate;
        candidate.text.assign(1, static_cast<char32_t>(hit.cp));
        candidate.score = hit.rank == imfw::dat::kUnknownRank
                              ? 0
                              : static_cast<int>(1000000u - hit.rank);
        candidate.glyph_visible = (hit.tier == 0);
        std::uint32_t rank = 0;
        std::string reading;
        std::uint8_t tier = 0;
        if (table.find_codepoint(static_cast<char32_t>(hit.cp), rank, reading,
                                 tier)) {
            candidate.annotation = annotated_reading(reading);
            candidate.glyph_visible = (tier == 0);
        }
        out.push_back(std::move(candidate));
    }
    return out;
}

#if defined(__GNUC__) || defined(__clang__)
#define RPY_WEAK __attribute__((weak))
#else
#define RPY_WEAK
#endif

// Like dat_source.cpp, the readable-side Win32/Haiku implementation
// (host/umode_source_win.cpp / host/umode_source_haiku.cpp) lives in this
// same static library and is only pulled in if a strong reference exists.
// A weak stub inside an archive member that is already linked satisfies the
// reference by itself, so the strong member is never searched: the .ime
// stayed U-mode-blind while parsing code was present (found on the guest,
// 2026-12-31). ROSPINYIN_REQUIRE_SYSTEM_TABLE compiles the stub out there,
// turning a missing real loader into an undefined-reference link error.
#if !defined(ROSPINYIN_REQUIRE_SYSTEM_TABLE)
RPY_WEAK std::shared_ptr<const UModeIndex> load_umode_index() {
    return nullptr;
}
#endif

}  // namespace rospinyin::umode
