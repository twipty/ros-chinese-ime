// RosPinyin - Simplified Chinese pinyin IME for ReactOS
// SPDX-License-Identifier: MIT
// See LICENSE and NOTICE.txt at the repository root.
//
// M6 S2 R3 (owner 2026-12-01): full/halfwidth is a CHARACTER WIDTH control,
// independent of Chinese-vs-English punctuation. Two contracts are pinned:
//   1. apply_character_width() maps ASCII letters/digits/symbols to U+FFxx and
//      leaves CJK / already-fullwidth / control code points alone;
//   2. apply_settings_to_session() derives the punctuation gate from the
//      punctuation setting alone -- a width flip cannot change punctuation.

#include <imfw/character_width.hpp>
#include <imfw/session_state.hpp>

#include <cstdio>

namespace {

int failures = 0;

void check(bool condition, const char* what) {
    if (!condition) {
        std::fprintf(stderr, "character width test failed: %s\n", what);
        ++failures;
    }
}

}  // namespace

int main() {
    using imfw::apply_character_width;

    // Halfwidth is the identity function.
    const std::u32string ascii = U"abcXYZ012!@#";
    check(apply_character_width(ascii, false) == ascii,
          "halfwidth: ASCII passes through unchanged");

    // Fullwidth maps printable ASCII into U+FF01..U+FF5E (+0xFEE0).
    const std::u32string full = apply_character_width(ascii, true);
    check(full.size() == ascii.size(), "fullwidth: length unchanged");
    check(full == U"\uFF41\uFF42\uFF43\uFF38\uFF39\uFF3A"
                  U"\uFF10\uFF11\uFF12\uFF01\uFF20\uFF03",
          "fullwidth: letters, digits and symbols map to U+FFxx");

    // Space is the one special case: U+3000 ideographic space, not U+FF00.
    check(apply_character_width(U" ", true) == U"\u3000",
          "fullwidth: space becomes U+3000");

    // Non-ASCII is untouched: CJK candidates and Chinese punctuation glyphs
    // must never be widened a second time.
    const std::u32string mixed = U"\u4F60\uFF0C\u3002";
    check(apply_character_width(mixed, true) == mixed,
          "fullwidth: CJK and fullwidth punctuation pass through");

    // Controls (e.g. tab emitted by a soft key) are not printable ASCII.
    const std::u32string ctrl = std::u32string(1, U'\t');
    check(apply_character_width(ctrl, true) == ctrl,
          "fullwidth: control characters pass through");

    // ---- the two controls are independent -------------------------------
    // Punctuation gate follows the punctuation setting only. A fullwidth flip
    // in Settings must never touch it, and vice versa.
    imfw::Settings settings;
    settings.fullwidth = false;
    settings.force_english_punctuation = true;
    imfw::ImeSessionState session;
    imfw::apply_settings_to_session(session, settings);
    check(!session.fullwidth, "session: halfwidth from settings");
    check(!session.punct_fullwidth,
          "session: English punctuation gate from punctuation setting");

    settings.fullwidth = true;  // legacy persisted value must not seed a session
    imfw::apply_settings_to_session(session, settings);
    check(!session.fullwidth,
          "session: persisted fullwidth does not seed a new session");
    check(!session.punct_fullwidth,
          "width setting does not change the punctuation gate");

    settings.fullwidth = false;
    settings.force_english_punctuation = false;  // punctuation-only flip
    imfw::apply_settings_to_session(session, settings);
    check(!session.fullwidth,
          "punctuation-only flip does not change character width");
    check(session.punct_fullwidth,
          "session: Chinese punctuation gate restored");

    if (failures != 0) {
        std::fprintf(stderr, "%d character width test(s) failed\n", failures);
        return 1;
    }
    std::printf("RosPinyin character width OK (independent controls)\n");
    return 0;
}
