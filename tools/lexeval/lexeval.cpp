// RosPinyin - Simplified Chinese pinyin IME for ReactOS
// SPDX-License-Identifier: MIT
// See LICENSE and NOTICE.txt at the repository root.
//
// P11 word-band evaluation: feed a sample list of (pinyin -> expected word)
// through the *real* session and report how often the expected word is the
// first candidate, and how often it at least makes the first page.
//
// Why the real session and not a re-implementation of the ordering: rank,
// tone merging, the 词优先/字兜底 mix and the M5 sentence boost all live in
// pinyin_session.cpp. A python re-derivation would silently drift the moment
// any of those change; this tool keeps the number honest by construction.
//
// The samples come from tools/lexeval/gen_samples.py, which picks words by an
// external frequency source (wordfreq), NOT by our own rank -- otherwise the
// result would be 100% by construction and measure nothing.
//
// Usage:
//   rospinyin-lexeval --char-dat <rospinyin.dat> --lexicon <...lexicon.dat>
//                     --samples tools/lexeval/lexeval-500.tsv [--fail-under 60]

#include <imfw/code_table.hpp>
#include <imfw/engine.hpp>
#include <rospinyin/pinyin.hpp>
#include <rospinyin/pinyin_session.hpp>

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace {

std::u32string from_utf8(const std::string& text) {
    std::u32string out;
    for (std::size_t i = 0; i < text.size();) {
        const unsigned char c = static_cast<unsigned char>(text[i]);
        char32_t cp = 0;
        std::size_t extra = 0;
        if (c < 0x80) {
            cp = c;
        } else if ((c & 0xE0) == 0xC0) {
            cp = c & 0x1F;
            extra = 1;
        } else if ((c & 0xF0) == 0xE0) {
            cp = c & 0x0F;
            extra = 2;
        } else {
            cp = c & 0x07;
            extra = 3;
        }
        ++i;
        for (std::size_t k = 0; k < extra && i < text.size(); ++k, ++i) {
            cp = (cp << 6) | (static_cast<unsigned char>(text[i]) & 0x3F);
        }
        out.push_back(cp);
    }
    return out;
}

std::string encode_utf8(const std::u32string& text) {
    std::string out;
    for (const char32_t cp : text) {
        if (cp < 0x80) {
            out.push_back(static_cast<char>(cp));
        } else if (cp < 0x800) {
            out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else {
            out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        }
    }
    return out;
}

bool read_file(const std::string& path, std::string& out) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    out.assign(std::istreambuf_iterator<char>(in),
               std::istreambuf_iterator<char>());
    return true;
}

struct Sample {
    std::string pinyin;
    std::u32string word;
    double zipf = 0.0;
    bool neutral = false;
};

std::vector<Sample> load_samples(const std::string& path) {
    std::vector<Sample> samples;
    std::ifstream in(path);
    std::string line;
    while (std::getline(in, line)) {
        if (line.empty() || line[0] == '#') continue;
        const std::size_t t1 = line.find('\t');
        if (t1 == std::string::npos) continue;
        const std::size_t t2 = line.find('\t', t1 + 1);
        const std::size_t t3 = t2 == std::string::npos
                                   ? std::string::npos
                                   : line.find('\t', t2 + 1);
        Sample s;
        s.pinyin = line.substr(0, t1);
        const std::string word = t2 == std::string::npos
                                     ? line.substr(t1 + 1)
                                     : line.substr(t1 + 1, t2 - t1 - 1);
        s.word = from_utf8(word);
        if (t2 != std::string::npos) {
            s.zipf = std::atof(line.c_str() + t2 + 1);
        }
        if (t3 != std::string::npos) {
            s.neutral = line[t3 + 1] == '1';
        }
        if (!s.pinyin.empty() && !s.word.empty()) samples.push_back(std::move(s));
    }
    return samples;
}

struct Tally {
    int total = 0;
    int first = 0;
    int page = 0;   // appeared within the first 9 candidates
    int missing = 0;
};

void print_row(const char* label, const Tally& t) {
    const double pct = t.total ? 100.0 * t.first / t.total : 0.0;
    const double page = t.total ? 100.0 * t.page / t.total : 0.0;
    std::printf("  %-10s n=%-4d 首选 %5.1f%%  首页 %5.1f%%  未出现 %d\n",
                label, t.total, pct, page, t.missing);
}

}  // namespace

int main(int argc, char** argv) {
    std::string char_dat, lexicon, samples_path;
    std::string probe;
    double fail_under = -1.0;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        const bool has_next = i + 1 < argc;
        if (arg == "--char-dat" && has_next) {
            char_dat = argv[++i];
        } else if (arg == "--lexicon" && has_next) {
            lexicon = argv[++i];
        } else if (arg == "--samples" && has_next) {
            samples_path = argv[++i];
        } else if (arg == "--probe" && has_next) {
            probe = argv[++i];
        } else if (arg == "--fail-under" && has_next) {
            fail_under = std::atof(argv[++i]);
        } else {
            std::fprintf(stderr, "unknown argument: %s\n", arg.c_str());
        }
    }
    if (char_dat.empty() || lexicon.empty()) {
        std::fprintf(stderr,
                     "usage: %s --char-dat <dat> --lexicon <dat>"
                     " (--samples <tsv> [--fail-under <pct>] | --probe <pinyin>)\n",
                     argv[0]);
        return 2;
    }
    if (samples_path.empty() && probe.empty()) {
        std::fprintf(stderr, "need --samples or --probe\n");
        return 2;
    }

    std::string char_bytes, lex_bytes;
    if (!read_file(char_dat, char_bytes)) {
        std::fprintf(stderr, "cannot read %s\n", char_dat.c_str());
        return 2;
    }
    if (!read_file(lexicon, lex_bytes)) {
        std::fprintf(stderr, "cannot read %s\n", lexicon.c_str());
        return 2;
    }

    auto table = std::make_shared<imfw::CodeTable>();
    const std::size_t chars = table->load_dat(
        std::string_view(char_bytes.data(), char_bytes.size()),
        &rospinyin::pinyin::syllable_of);
    const std::size_t words = table->load_lexicon_dat(
        std::string_view(lex_bytes.data(), lex_bytes.size()),
        &rospinyin::pinyin::syllable_of);
    if (chars == 0 || words == 0) {
        std::fprintf(stderr, "failed to load tables: chars=%zu words=%zu\n",
                     chars, words);
        return 2;
    }

    const auto samples = load_samples(samples_path);
    if (samples.empty() && probe.empty()) {
        std::fprintf(stderr, "no samples in %s\n", samples_path.c_str());
        return 2;
    }

    std::shared_ptr<const imfw::CodeTable> shared = table;

    if (!probe.empty()) {
        rospinyin::PinyinSession session(shared);
        session.on_select(true);  // a fresh session is inactive until selected
        for (const char ch : probe) {
            session.feed(static_cast<char32_t>(
                static_cast<unsigned char>(ch)));
        }
        std::printf("probe %s | composition=%s | 音节=%zu | 候选=%zu\n",
                    probe.c_str(), session.composition().c_str(),
                    session.syllables().size(), session.candidates().size());
        std::printf("表: is_code=%d words=%zu chars=%zu\n",
                    shared->is_code(probe) ? 1 : 0,
                    shared->lookup_words(probe).size(),
                    shared->lookup(probe).size());
        std::size_t i = 0;
        for (const auto& cand : session.candidates()) {
            std::printf("  %zu. %s  (%d)\n", ++i,
                        encode_utf8(cand.text).c_str(), cand.score);
            if (i == 9) break;
        }
        return 0;
    }
    Tally all, two, three, four, neutral, plain;
    std::vector<std::string> misses;

    for (const Sample& s : samples) {
        rospinyin::PinyinSession session(shared);
        session.on_select(true);  // a fresh session is inactive until selected
        for (const char ch : s.pinyin) {
            session.feed(static_cast<char32_t>(
                static_cast<unsigned char>(ch)));
        }
        const auto& cands = session.candidates();
        int position = 0;
        for (std::size_t i = 0; i < cands.size(); ++i) {
            if (cands[i].text == s.word) {
                position = static_cast<int>(i) + 1;
                break;
            }
        }

        ++all.total;
        if (position == 1) ++all.first;
        if (position >= 1 && position <= 9) ++all.page;
        if (position == 0) {
            ++all.missing;
            if (misses.size() < 20) {
                std::string first_text = cands.empty()
                                             ? std::string("(空)")
                                             : encode_utf8(cands[0].text);
                misses.push_back(s.pinyin + " -> 期望 " + encode_utf8(s.word) +
                                 "，实得 " + first_text);
            }
        }

        Tally* bucket = s.word.size() >= 4 ? &four
                       : s.word.size() == 3 ? &three
                                           : &two;
        ++bucket->total;
        if (position == 1) ++bucket->first;
        if (position >= 1 && position <= 9) ++bucket->page;
        if (position == 0) ++bucket->missing;

        // DEF-014 split: a keyed word whose stored key carries a neutral-tone
        // digit (5) can never match, because is_tone_digit() stops at 4.
        Tally* tone = s.neutral ? &neutral : &plain;
        ++tone->total;
        if (position == 1) ++tone->first;
        if (position >= 1 && position <= 9) ++tone->page;
        if (position == 0) ++tone->missing;
    }

    std::printf("词库: %zu 字 / %zu 词 | 样本: %zu\n", chars, words,
                samples.size());
    std::printf("--- 词带首选命中（P11）---\n");
    print_row("全部", all);
    print_row("2 字", two);
    print_row("3 字", three);
    print_row("4 字", four);
    std::printf("--- 按轻声（DEF-014）拆分 ---\n");
    print_row("含轻声", neutral);
    print_row("无轻声", plain);
    const double first_pct = all.total ? 100.0 * all.first / all.total : 0.0;
    std::printf("首选命中率 %.2f%%（%d/%d），首页命中率 %.2f%%\n", first_pct,
                all.first, all.total,
                all.total ? 100.0 * all.page / all.total : 0.0);
    if (!misses.empty()) {
        std::printf("--- 未进前 9 的样本（前 %zu 条）---\n", misses.size());
        for (const auto& m : misses) std::printf("  %s\n", m.c_str());
    }
    if (fail_under >= 0.0 && first_pct < fail_under) {
        std::fprintf(stderr, "FAIL: 首选命中率 %.2f%% < %.2f%%\n", first_pct,
                     fail_under);
        return 1;
    }
    return 0;
}
