// RosPinyin - Simplified Chinese pinyin IME for ReactOS
// SPDX-License-Identifier: MIT
//
// M5 S2 (TDD red first): pure-logic tests for whole-sentence decoding and the
// self-learning user lexicon. No Windows headers, no dat files, no network.
// The code table is built in memory from a handful of readings and words.

#include <rospinyin/sentence_decode.hpp>
#include <rospinyin/user_lexicon.hpp>
#include <rospinyin/pinyin_session.hpp>

#include <chrono>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

namespace {

int failures = 0;

void check(bool condition, const char* what) {
    if (!condition) {
        std::fprintf(stderr, "sentence decode test failed: %s\n", what);
        ++failures;
    }
}

imfw::CodeTable make_sentence_table() {
    imfw::CodeTable table;
    // Single characters: rank is the pinyin CharEntry frequency (lower first).
    rospinyin::add_reading(table, U'中', 7, "zho1ng");
    rospinyin::add_reading(table, U'文', 8, "we2n");
    rospinyin::add_reading(table, U'输', 20, "shu1");
    rospinyin::add_reading(table, U'入', 21, "ru4");
    rospinyin::add_reading(table, U'法', 22, "fa3");
    rospinyin::add_reading(table, U'金', 30, "ji1n");
    rospinyin::add_reading(table, U'蟹', 31, "xi4e");
    rospinyin::add_reading(table, U'贷', 32, "da4i");
    // M4 words: the decoder must stitch these into one sentence even though
    // there is no "zhongwenshurufa" whole-key entry.
    table.add_word(U"中文", 3, 2, "zhongwen");
    table.add_word(U"输入", 4, 2, "shuru");
    table.add_word(U"输入法", 5, 3, "shurufa");
    table.build_index();
    return table;
}

}  // namespace

int main() {
    using namespace rospinyin;
    const imfw::CodeTable table = make_sentence_table();

    // ---- lattice: every possible segmentation, not just the longest -------
    const auto xian = enumerate_segmentations("xian", table);
    bool have_single = false;
    bool have_split = false;
    for (const auto& one : xian) {
        if (one.size() == 1 && one[0] == "xian") have_single = true;
        if (one.size() == 2 && one[0] == "xi" && one[1] == "an") have_split = true;
    }
    // "xian" needs readings for xi/an to have a split; add them explicitly.
    {
        imfw::CodeTable t2;
        rospinyin::add_reading(t2, U'西', 100, "xi1");
        rospinyin::add_reading(t2, U'安', 200, "an1");
        rospinyin::add_reading(t2, U'先', 50, "xia1n");
        t2.build_index();
        const auto segs = enumerate_segmentations("xian", t2);
        bool single = false;
        bool split = false;
        for (const auto& one : segs) {
            if (one.size() == 1 && one[0] == "xian") single = true;
            if (one.size() == 2 && one[0] == "xi" && one[1] == "an") split = true;
        }
        check(single, "lattice must include the longest single syllable");
        check(split, "lattice must include the [xi][an] split");
    }
    (void)have_single;
    (void)have_split;

    // ---- AC1: whole-sentence decode via Viterbi over words + chars ---------
    const auto syllables = segment_syllables("zhongwenshurufa", table);
    check(syllables.size() == 5, "zhongwenshurufa splits into five syllables");
    const DecodedSentence decoded = decode_sentence(syllables, table, nullptr);
    check(decoded.text == U"中文输入法",
          "AC1: Viterbi must stitch 中文输入法 from words + characters");
    check(decoded.syllable_count == syllables.size(),
          "AC1: the decoded sentence covers every syllable");

    // ---- AC3: empty user lexicon still decodes from the general table ------
    UserLexicon empty;
    const DecodedSentence cold = decode_sentence(syllables, table, &empty);
    check(cold.text == U"中文输入法",
          "AC3: an empty user lexicon still yields a whole sentence");

    // ---- AC2: threshold is exactly three observations --------------------
    UserLexicon lex;
    lex.observe("jinxiedai", U"金蟹贷");
    lex.observe("jinxiedai", U"金蟹贷");
    check(lex.lookup("jinxiedai").empty(),
          "AC2: two observations must not promote a word");
    lex.observe("jinxiedai", U"金蟹贷");
    const auto promoted = lex.lookup("jinxiedai");
    check(promoted.size() == 1 && promoted[0].text == U"金蟹贷",
          "AC2: the third observation promotes the word");
    check(lex.size() == 1, "AC2: exactly one promoted word");

    // A promoted user word outranks the general word/character path.
    const auto jxd = segment_syllables("jinxiedai", table);
    const DecodedSentence learned = decode_sentence(jxd, table, &lex);
    check(learned.text == U"金蟹贷",
          "AC2: a promoted user word wins the decode");

    // P2-3: the count weight must saturate. Without a cap, 100000 selections
    // produced a 30x larger score than 100 selections for the same word,
    // letting one user entry dominate arbitrary M4 paths forever.
    UserLexicon capped_user;
    UserLexicon runaway_user;
    for (int i = 0; i < 100; ++i) {
        capped_user.observe("jinxiedai", U"金蟹贷");
    }
    for (int i = 0; i < 100000; ++i) {
        runaway_user.observe("jinxiedai", U"金蟹贷");
    }
    const DecodedSentence capped = decode_sentence(jxd, table, &capped_user);
    const DecodedSentence runaway =
        decode_sentence(jxd, table, &runaway_user);
    check(capped.text == U"金蟹贷" && runaway.text == U"金蟹贷",
          "P2-3: both capped and repeated words still decode to the word");
    check(capped.score == runaway.score,
          "P2-3: repeated self-learning cannot grow the weight without bound");

    // ---- AC4: damaged / truncated / oversized data is silently discarded -
    UserLexicon broken;
    check(!broken.deserialize("this is not a lexicon"),
          "AC4: garbage data must be rejected");
    check(broken.size() == 0, "AC4: a rejected load leaves an empty lexicon");
    check(!broken.deserialize("3\tjinxiedai\t\xFF\xFE"),
          "AC4: an invalid UTF-8 payload must be rejected");

    // ---- AC9: export keeps the source intact -----------------------------
    const std::string exported = lex.serialize();
    check(exported.find("jinxiedai") != std::string::npos,
          "AC9: export contains the syllable key");
    check(lex.lookup("jinxiedai").size() == 1,
          "AC9: serialize does not mutate the source lexicon");
    UserLexicon restored;
    check(restored.deserialize(exported), "AC9: exported data round-trips");
    check(restored.lookup("jinxiedai").size() == 1,
          "AC9: round-trip preserves the promoted word");

    // ---- AC7: benchmark, single typical decode well under 50 ms ----------
    // Input length: 15 syllables (zhongwenshurufa x3); machine: build host,
    // wall clock. Measure the worst of 100 consecutive decodes.
    const std::vector<std::string> long_input = {
        "zhong", "wen", "shu", "ru", "fa", "zhong", "wen", "shu", "ru", "fa",
        "zhong", "wen", "shu", "ru", "fa"};
    double worst_ms = 0.0;
    for (int i = 0; i < 100; ++i) {
        const auto start = std::chrono::steady_clock::now();
        const DecodedSentence out = decode_sentence(long_input, table, &empty);
        const auto elapsed = std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - start);
        if (elapsed.count() > worst_ms) worst_ms = elapsed.count();
        check(out.text.size() >= 5, "benchmark input must decode");
    }
    check(worst_ms < 50.0, "AC7: a 15-syllable decode must take < 50 ms");
    std::printf("sentence decode benchmark worst = %.3f ms\n", worst_ms);

    if (failures != 0) {
        std::fprintf(stderr, "%d sentence decode test(s) failed\n", failures);
        return 1;
    }
    std::printf("RosPinyin sentence decode OK (lattice + Viterbi + learning)\n");
    return 0;
}
