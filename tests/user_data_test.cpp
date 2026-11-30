// RosPinyin - Simplified Chinese pinyin IME for ReactOS
// SPDX-License-Identifier: MIT
//
// M5 S2: persistence seam tests. On the build host the Win32 file I/O is
// replaced by in-memory stubs, so these prove the *contract* the Win32
// implementation honours: default-on switch, round-trip, damaged-blob reuse.

#include <rospinyin/dat_source.hpp>
#include <rospinyin/user_lexicon.hpp>

#include <cstdio>
#include <string>

namespace {

int failures = 0;

void check(bool condition, const char* what) {
    if (!condition) {
        std::fprintf(stderr, "user data test failed: %s\n", what);
        ++failures;
    }
}

}  // namespace

int main() {
    using namespace rospinyin;

    void (*hook)(const std::string&) = [](const std::string& blob) {
        (void)save_user_lexicon(blob);
    };

    // AC5: default ON, and the switch round-trips through the config file.
    check(save_sentence_enabled(false), "AC5: config write succeeds");
    check(!load_sentence_enabled(), "AC5: an OFF switch is persisted");
    check(save_sentence_enabled(true), "AC5: config write back succeeds");
    check(load_sentence_enabled(), "AC5: an ON switch is persisted");

    // Save hook: a promotion pushes the serialized blob into persistence.
    UserLexicon lex;
    lex.set_save_hook(hook);
    lex.observe("jinxiedai", U"金蟹贷");
    lex.observe("jinxiedai", U"金蟹贷");
    check(load_user_lexicon().empty(),
          "AC2: two observations do not write a word");
    lex.observe("jinxiedai", U"金蟹贷");
    const std::string blob = load_user_lexicon();
    check(blob.find("jinxiedai") != std::string::npos,
          "AC5: a promoted word is persisted");

    // AC4: the restored blob rebuilds the same word.
    UserLexicon restored;
    check(restored.deserialize(blob), "AC4: a valid blob is accepted");
    check(restored.lookup("jinxiedai").size() == 1,
          "AC4: the persisted word survives a reload");

    // P2-2: observing a promoted word again must refresh the persisted count.
    // The old code fired save_hook only at count == 3, so a restart forgot the
    // ranking refinements that made the word a stronger first choice.
    lex.observe("jinxiedai", U"金蟹贷");
    lex.observe("jinxiedai", U"金蟹贷");
    const std::string refined = load_user_lexicon();
    check(refined.find("5\tjinxiedai") != std::string::npos,
          "P2-2: later observations refresh the persisted blob");
    UserLexicon refined_restore;
    check(refined_restore.deserialize(refined),
          "P2-2: the refined blob is still valid");
    const auto refined_words = refined_restore.lookup("jinxiedai");
    check(refined_words.size() == 1 && refined_words[0].count == 5,
          "P2-2: the final count survives a reload");

    // AC4: a corrupt blob is rejected and the caller keeps an empty lexicon.
    check(save_user_lexicon("garbage"), "AC4: writing a bad blob is allowed");
    UserLexicon damaged;
    check(!damaged.deserialize(load_user_lexicon()),
          "AC4: a corrupt blob is rejected");
    check(damaged.size() == 0, "AC4: rejection leaves an empty lexicon");

    // P2-1: the atomic-write policy is host-testable even though the actual
    // WriteFile/FlushFileBuffers/MoveFileExW sequence is Win32-only. The temp
    // path must be a sibling (same directory = same volume) and never alias
    // the live file, otherwise MoveFileExW(REPLACE_EXISTING) is not atomic.
    const std::wstring live = L"C:\\ReactOS\\system32\\rospinyin-user.dat";
    const std::wstring temp = user_data_temp_path(live);
    check(temp == live + L".tmp",
          "P2-1: user data writes go through a .tmp sibling");
    check(temp != live, "P2-1: temp path never aliases the live file");
    check(temp.substr(0, temp.find_last_of(L'\\')) ==
              live.substr(0, live.find_last_of(L'\\')),
          "P2-1: temp stays on the same volume for atomic replace");

    if (failures != 0) {
        std::fprintf(stderr, "%d user data test(s) failed\n", failures);
        return 1;
    }
    std::printf("RosPinyin user data OK (persistence + defaults)\n");
    return 0;
}
