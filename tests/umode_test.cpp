// RosPinyin - Simplified Chinese pinyin IME for ReactOS
// SPDX-License-Identifier: MIT
//
// U1/M6-F2 host tests: U-mode component-pinyin index, state machine and
// M5 learning isolation (S0 AC1-AC6). Pure C++17, no Windows headers.

#include <rospinyin/pinyin_session.hpp>
#include <rospinyin/umode_index.hpp>
#include <rospinyin/user_lexicon.hpp>
#include <rospinyin/umode_guard.hpp>

#include <imfw/settings.hpp>

#include <chrono>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace {

int failures = 0;

void check(bool condition, const char* what) {
    if (!condition) {
        std::fprintf(stderr, "umode test failed: %s\n", what);
        ++failures;
    }
}

void put_u32(std::string& out, std::uint32_t value) {
    out.push_back(static_cast<char>(value & 0xFF));
    out.push_back(static_cast<char>((value >> 8) & 0xFF));
    out.push_back(static_cast<char>((value >> 16) & 0xFF));
    out.push_back(static_cast<char>((value >> 24) & 0xFF));
}

// Build a small RPU1 image in the exact on-disk layout of build_umode_dat.py.
std::string make_synthetic_index(
    const std::vector<std::pair<std::string, std::vector<char32_t>>>& rows) {
    std::string pool, seq_table, rec_table;
    for (const auto& row : rows) {
        const std::uint32_t key_off = static_cast<std::uint32_t>(pool.size());
        pool += row.first;
        pool.push_back('\0');
        const std::uint32_t rec_off =
            static_cast<std::uint32_t>(rec_table.size() / 12);
        for (char32_t cp : row.second) {
            put_u32(rec_table, static_cast<std::uint32_t>(cp));
            put_u32(rec_table, 100);
            rec_table.push_back('\0');
            rec_table.append(3, '\0');
        }
        put_u32(seq_table, key_off);
        put_u32(seq_table, static_cast<std::uint32_t>(row.first.size()));
        put_u32(seq_table, rec_off);
        put_u32(seq_table, static_cast<std::uint32_t>(row.second.size()));
    }
    std::string blob;
    blob += "RPU1";
    put_u32(blob, 1);                                       // version
    put_u32(blob, 0);                                       // flags
    put_u32(blob, static_cast<std::uint32_t>(rows.size())); // seq_count
    put_u32(blob, static_cast<std::uint32_t>(rec_table.size() / 12));
    put_u32(blob, static_cast<std::uint32_t>(pool.size()));
    put_u32(blob, 32);
    put_u32(blob, 32 + static_cast<std::uint32_t>(seq_table.size()));
    return blob + seq_table + rec_table + pool;
}

std::shared_ptr<imfw::CodeTable> make_table() {
    auto table = std::make_shared<imfw::CodeTable>();
    rospinyin::add_reading(*table, U'明', 121, "mi2ng");
    rospinyin::add_reading(*table, U'林', 364, "lin2");
    rospinyin::add_reading(*table, U'软', 1043, "rua3n");
    rospinyin::add_reading(*table, U'淼', 4600, "mia3o");
    rospinyin::add_reading(*table, U'休', 1082, "xiu1");
    rospinyin::add_reading(*table, U'日', 900, "ri4");
    rospinyin::add_reading(*table, U'月', 901, "yue4");
    rospinyin::add_reading(*table, U'木', 902, "mu4");
    rospinyin::add_reading(*table, U'你', 10, "ni3");
    rospinyin::add_reading(*table, U'好', 11, "hao3");
    table->add_word(U"你好", 3, 2, "nihao");
    table->build_index();
    return table;
}

std::shared_ptr<const rospinyin::umode::UModeIndex> make_index() {
    return rospinyin::umode::UModeIndex::parse(make_synthetic_index({
        {"che qian", {U'软'}},
        {"mu mu", {U'林'}},
        {"ren mu", {U'休'}},
        {"ri yue", {U'明'}},
        {"shui shui shui", {U'淼'}},
    }));
}

void feed_ascii(rospinyin::PinyinSession& session, const char* text) {
    for (const char* p = text; *p != '\0'; ++p) {
        session.feed(static_cast<char32_t>(static_cast<unsigned char>(*p)));
    }
}

bool has_candidate(const rospinyin::PinyinSession& session, char32_t cp) {
    const std::u32string one(1, cp);
    for (const auto& c : session.candidates()) {
        if (c.text == one) return true;
    }
    return false;
}

void test_annotations() {
    using rospinyin::umode::annotated_reading;
    check(annotated_reading("mi2ng") == "míng", "mi2ng -> míng");
    check(annotated_reading("ri4") == "rì", "ri4 -> rì");
    check(annotated_reading("rua3n") == "ruǎn", "rua3n -> ruǎn");
    check(annotated_reading("lv4") == "lǜ", "lv4 -> lǜ");
    check(annotated_reading("jiu1") == "jiū", "jiu1 -> jiū (iu marks u)");
    check(annotated_reading("gui4") == "guì", "gui4 -> guì (ui marks i)");
    check(annotated_reading("zhong") == "zhong", "no tone digit -> unchanged");
}

void test_ac1_candidates() {
    auto index = make_index();
    auto table = make_table();
    check(index != nullptr && index->valid(), "synthetic index parses");
    rospinyin::PinyinSession session(table, nullptr, true, index, true);
    session.on_select(true);
    feed_ascii(session, "uriyue");
    check(session.composition() == "uriyue", "AC1 composition uriyue");
    check(session.syllables().size() == 3 && session.syllables()[0] == "u" &&
              session.syllables()[1] == "ri" && session.syllables()[2] == "yue",
          "AC1 segments [u][ri][yue]");
    check(has_candidate(session, U'明'), "AC1 candidate 明");
    bool annotated = false;
    for (const auto& c : session.candidates()) {
        if (c.text == U"明") annotated = (c.annotation == "míng");
    }
    check(annotated, "AC1 明 carries annotated reading míng");
}

void test_ac2_fallback() {
    auto index = make_index();
    auto table = make_table();
    // Non-U-prefix strings must be indistinguishable from the pre-U engine.
    for (const char* word : {"usb", "Uber", "uv"}) {
        rospinyin::PinyinSession session(table, nullptr, true, index, true);
        rospinyin::PinyinSession baseline(table, nullptr, true, nullptr, false);
        session.on_select(true);
        baseline.on_select(true);
        feed_ascii(session, word);
        feed_ascii(baseline, word);
        check(session.composition() == baseline.composition(),
              (std::string("AC2 fallback composition for ") + word).c_str());
        check(session.candidates().size() == baseline.candidates().size(),
              (std::string("AC2 fallback candidates for ") + word).c_str());
    }
    // Lone 'u' and legal U prefixes stay in pending state with no U candidates.
    for (const char* word : {"u", "ush"}) {
        rospinyin::PinyinSession session(table, nullptr, true, index, true);
        session.on_select(true);
        feed_ascii(session, word);
        check(session.composition() == word && session.candidates().empty(),
              (std::string("AC2 U-pending, no candidates for ") + word).c_str());
    }
    // With the switch off, U-mode never activates even for a valid sequence.
    rospinyin::PinyinSession off(table, nullptr, true, index, false);
    off.on_select(true);
    feed_ascii(off, "uriyue");
    check(!has_candidate(off, U'明'), "AC2 u_mode_enabled=false disables U-mode");
}

void test_ac3_editing() {
    auto index = make_index();
    auto table = make_table();
    {
        rospinyin::PinyinSession session(table, nullptr, true, index, true);
        session.on_select(true);
        feed_ascii(session, "uriyue");
        session.backspace();  // "uriyu"
        check(session.composition() == "uriyu", "AC3 backspace one char");
        for (int i = 0; i < 6 && !session.composition().empty(); ++i) {
            session.backspace();
        }
        check(session.composition().empty(), "AC3 backspace exits cleanly");
        feed_ascii(session, "uriyue");
        check(has_candidate(session, U'明'), "AC3 U-mode re-enters after exit");
        const imfw::Result r = session.cancel();
        check(r.action == imfw::Action::Absorb && session.composition().empty(),
              "AC3 Esc clears");
    }
    {
        rospinyin::PinyinSession session(table, nullptr, true, index, true);
        session.on_select(true);
        feed_ascii(session, "uRiYue");
        const imfw::Result r = session.commit_raw();
        check(r.action == imfw::Action::Commit && r.commit_text == U"uRiYue",
              "AC3 Enter raw commit preserves case");
    }
}

void test_ac4_no_learning() {
    auto index = make_index();
    auto table = make_table();
    rospinyin::UserLexicon user;
    {
        rospinyin::PinyinSession session(table, &user, true, index, true);
        session.on_select(true);
        feed_ascii(session, "uriyue");
        check(has_candidate(session, U'明'), "AC4 U candidate present");
        const imfw::Result r = session.commit_text(U"明");
        check(r.action == imfw::Action::Commit, "AC4 U commit emits 明");
        check(user.serialize().empty(), "AC4 U commit does not learn");
        check(session.composition().empty(), "AC4 U commit clears composition");
        // Ordinary pinyin commit still learns (3 observations promote 你好).
        for (int i = 0; i < 3; ++i) {
            feed_ascii(session, "nihao");
            session.commit_text(U"你好");
        }
        check(user.size() == 1, "AC4 ordinary pinyin still learns");
    }
}

void test_ac5_guard_and_settings() {
    imfw::Settings settings;
    check(settings.u_mode_enabled, "AC5 u_mode_enabled defaults true");
    const std::string blob = settings.serialize();
    check(blob.find("u_mode_enabled=1\n") != std::string::npos,
          "AC5 settings serialize u_mode_enabled");
    settings.u_mode_enabled = false;
    check(imfw::Settings::deserialize(blob).u_mode_enabled,
          "AC5 settings deserialize u_mode_enabled");
    check(!imfw::Settings::deserialize("u_mode_enabled=0\n").u_mode_enabled,
          "AC5 settings deserialize false");
    imfw::Candidate plain;
    check(plain.annotation.empty(), "AC5 Candidate annotation defaults empty");

#ifdef ROSPINYIN_U_MODE_DAT_PATH
    std::ifstream file(ROSPINYIN_U_MODE_DAT_PATH, std::ios::binary);
    if (file) {
        const std::string bytes{std::istreambuf_iterator<char>(file),
                                std::istreambuf_iterator<char>()};
        check(bytes.size() == rospinyin::umode::kUmodeSize,
              "AC5 generated dat size matches guard");
        check(rospinyin::umode::UModeIndex::verify_guard(bytes),
              "AC5 generated dat SHA-256 matches guard");
        auto real_index = rospinyin::umode::UModeIndex::parse(bytes);
        check(real_index != nullptr && real_index->valid(),
              "AC5 generated dat parses");
        if (real_index) {
            auto table = make_table();
            const auto hit = real_index->query({"ri", "yue"}, *table, 8);
            check(!hit.empty() && hit.front().text == U"明",
                  "AC5 real index ri yue -> 明 first");
            const auto soft = real_index->query({"che", "qian"}, *table, 8);
            check(!soft.empty() && soft.front().text == U"软",
                  "AC5 real index che qian -> 软");
            const auto mass = real_index->query({"shui", "shui", "shui"}, *table, 8);
            check(!mass.empty() && mass.front().text == U"淼",
                  "AC5 real index shui shui shui -> 淼");

            // AC6: parse cost on the real ~600 KB table (informational).
            const auto t0 = std::chrono::steady_clock::now();
            auto again = rospinyin::umode::UModeIndex::parse(bytes);
            const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                                std::chrono::steady_clock::now() - t0)
                                .count();
            std::printf("umode parse: %lld ms (%u bytes, %u sequences)\n",
                        static_cast<long long>(ms),
                        rospinyin::umode::kUmodeSize,
                        rospinyin::umode::kUmodeSeqCount);
            check(again != nullptr && ms < 500, "AC6 parse stays lightweight");
        }
    }
#endif
}

void test_p1_observed_items() {
    // O4: the segmenter caps live in the generated guard header (single source
    // with build_umode_dat.py), not as literals in pinyin_session.cpp.
    check(rospinyin::umode::kUmodeMaxComponents == 4,
          "O4 kUmodeMaxComponents pinned to 4");
    check(rospinyin::umode::kUmodeMaxKeyBytes == 24,
          "O4 kUmodeMaxKeyBytes pinned to 24");

    auto index = make_index();
    auto table = make_table();
    {
        // O6: an apostrophe while still pending means "ordinary pinyin after
        // all": the lone guide 'u' is dropped and nothing stays in composition.
        rospinyin::PinyinSession session(table, nullptr, true, index, true);
        session.on_select(true);
        feed_ascii(session, "u");
        check(session.composition() == "u" && session.candidates().empty(),
              "O6 pending u before apostrophe");
        session.feed(U'\'');
        check(session.composition().empty(),
              "O6 u' leaves an empty composition (no stuck guide)");
        check(session.candidates().empty() && session.syllables().empty(),
              "O6 u' leaves no candidates or segments");
        feed_ascii(session, "nihao");
        bool has_nihao = false;
        for (const auto& c : session.candidates()) {
            if (c.text == U"你好") has_nihao = true;
        }
        check(has_nihao, "O6 ordinary pinyin works after u'");
    }
    {
        // O6: a longer pending prefix is replayed through ordinary pinyin too —
        // identical to a session that never knew about U-mode.
        rospinyin::PinyinSession session(table, nullptr, true, index, true);
        rospinyin::PinyinSession baseline(table, nullptr, true, nullptr, false);
        session.on_select(true);
        baseline.on_select(true);
        feed_ascii(session, "ush");
        feed_ascii(baseline, "ush");
        check(session.composition() == "ush", "O6 pending ush");
        session.feed(U'\'');
        baseline.feed(U'\'');
        check(session.composition() == baseline.composition(),
              "O6 ush' matches ordinary pinyin replay");
    }
}

}  // namespace

int main() {
    test_annotations();
    test_ac1_candidates();
    test_ac2_fallback();
    test_ac3_editing();
    test_ac4_no_learning();
    test_ac5_guard_and_settings();
    test_p1_observed_items();
    if (failures != 0) {
        std::fprintf(stderr, "umode: %d failure(s)\n", failures);
        return 1;
    }
    std::printf("umode: all checks passed\n");
    return 0;
}
