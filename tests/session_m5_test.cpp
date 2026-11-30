// RosPinyin - Simplified Chinese pinyin IME for ReactOS
// SPDX-License-Identifier: MIT
//
// M5 S2 session-level tests: whole-sentence candidates and self-learning wired
// into PinyinSession. The compatibility rule pinned here: a sentence candidate
// is promoted only when (a) the input is at least three syllables and (b) the
// winning Viterbi path is word-backed (an M4 or user word, not bare characters).
// That keeps the two-syllable M2/M4 behaviour ("zhongguo" -> 中 first) intact.

#include <rospinyin/pinyin_session.hpp>
#include <rospinyin/user_lexicon.hpp>

#include <cstdio>
#include <memory>
#include <string>

namespace {

int failures = 0;

void check(bool condition, const char* what) {
    if (!condition) {
        std::fprintf(stderr, "session M5 test failed: %s\n", what);
        ++failures;
    }
}

imfw::CodeTable make_table() {
    imfw::CodeTable table;
    rospinyin::add_reading(table, U'中', 7, "zho1ng");
    rospinyin::add_reading(table, U'文', 8, "we2n");
    rospinyin::add_reading(table, U'输', 20, "shu1");
    rospinyin::add_reading(table, U'入', 21, "ru4");
    rospinyin::add_reading(table, U'法', 22, "fa3");
    rospinyin::add_reading(table, U'金', 30, "ji1n");
    rospinyin::add_reading(table, U'蟹', 31, "xi4e");
    rospinyin::add_reading(table, U'贷', 32, "da4i");
    rospinyin::add_reading(table, U'国', 33, "guo2");
    table.add_word(U"中文", 3, 2, "zhongwen");
    table.add_word(U"输入", 4, 2, "shuru");
    table.add_word(U"输入法", 5, 3, "shurufa");
    table.build_index();
    return table;
}

void feed_string(rospinyin::PinyinSession& session, const char* text) {
    for (const char* p = text; *p != '\0'; ++p) {
        session.feed(static_cast<char32_t>(static_cast<unsigned char>(*p)));
    }
}

// Type jinxiedai and commit the first candidate repeatedly until the
// composition closes. Returns the number of commits made.
int learn_word(rospinyin::PinyinSession& session, const char* pinyin) {
    session.cancel();
    feed_string(session, pinyin);
    int commits = 0;
    while (!session.composition().empty() && commits < 8) {
        const imfw::Result r = session.feed(U' ');
        if (r.action != imfw::Action::Commit) break;
        ++commits;
    }
    return commits;
}

}  // namespace

int main() {
    using namespace rospinyin;
    const auto shared = std::make_shared<const imfw::CodeTable>(make_table());

    // Compatibility: two syllables keep the M2 character path.
    {
        PinyinSession session(shared);
        session.on_select(true);
        feed_string(session, "zhongguo");
        check(!session.candidates().empty() &&
                  session.candidates()[0].text == U"中",
              "2-syllable zhongguo must keep 中 first (no sentence override)");
    }

    // AC1: five syllables, word-backed path -> whole sentence first, and one
    // commit consumes every syllable.
    {
        PinyinSession session(shared);
        session.on_select(true);
        feed_string(session, "zhongwenshurufa");
        check(session.syllables().size() == 5,
              "AC1: zhongwenshurufa has five syllables");
        check(!session.candidates().empty() &&
                  session.candidates()[0].text == U"中文输入法",
              "AC1: the whole sentence must be the first candidate");
        const imfw::Result r = session.feed(U' ');
        check(r.action == imfw::Action::Commit &&
                  r.commit_text == U"中文输入法",
              "AC1: one commit emits the whole sentence");
        check(session.composition().empty(),
              "AC1: the sentence consumes every syllable");
    }

    // AC2 negative: two learning rounds must NOT surface the word.
    {
        UserLexicon lex;
        PinyinSession session(shared, &lex);
        session.on_select(true);
        check(learn_word(session, "jinxiedai") == 3,
              "AC2: three characters per round");
        learn_word(session, "jinxiedai");
        check(lex.size() == 0, "AC2: two rounds do not promote a word");
        session.cancel();
        feed_string(session, "jinxiedai");
        check(session.candidates().empty() ||
                  session.candidates()[0].text != U"金蟹贷",
              "AC2: the un-promoted word must not be a candidate");
    }

    // AC2 positive: three rounds promote; the fourth input offers the word
    // first and a single commit consumes all three syllables.
    {
        UserLexicon lex;
        PinyinSession session(shared, &lex);
        session.on_select(true);
        for (int i = 0; i < 3; ++i) {
            check(learn_word(session, "jinxiedai") == 3,
                  "AC2: each learning round commits three characters");
        }
        check(lex.size() == 1, "AC2: three rounds promote exactly one word");
        session.cancel();
        feed_string(session, "jinxiedai");
        check(!session.candidates().empty() &&
                  session.candidates()[0].text == U"金蟹贷",
              "AC2: the promoted word is the first candidate");
        const imfw::Result r = session.feed(U' ');
        check(r.commit_text == U"金蟹贷" && session.composition().empty(),
              "AC2: one commit emits the promoted word");
    }

    if (failures != 0) {
        std::fprintf(stderr, "%d session M5 test(s) failed\n", failures);
        return 1;
    }
    std::printf("RosPinyin session M5 OK (sentence + self-learning)\n");
    return 0;
}
