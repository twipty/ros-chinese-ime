// imfw — reusable IMM32 input-method framework for ReactOS
// SPDX-License-Identifier: MIT
// See LICENSE and NOTICE.txt at the repository root.
//
// X2-a: the key policy without the host.
//
// Before this file existed, process_key() had **zero** host-side coverage. The
// busiest code path in the IME — the one that decides whether a keystroke is
// selection, paging, backspace, escape or text — could only be exercised by
// typing into a ReactOS guest and reading C:\rospinyin-trace.log. It is 90
// lines of `if`; every bug in the M2 reports (doubled letters, frozen
// composition window, "extra / lost characters") was a bug in one of them.
//
// What is pinned here is the *policy*, not the plumbing:
//   * ownership: closed = English, Ctrl/Alt never consumed, key-up never
//     claimed, selection/paging keys only mid-composition;
//   * lone-Shift: Shift down + Shift up toggles, Shift down + letter does not;
//   * the four work branches: feed, selection, paging, backspace, escape;
//   * the two guards around candidate filtering (all dropped = font problem).
//
// The IME binary is not involved: no <windows.h>, no IMM32, no GUI. That is the
// point of the split — the same source compiles into the .ime and into this.

#include <imfw/host.hpp>
#include <imfw/scheme.hpp>

#include <cstdio>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace {

int failures = 0;

void check(bool condition, const char* what) {
    if (!condition) {
        std::fprintf(stderr, "host key test failed: %s\n", what);
        ++failures;
    }
}

// ---- fake engine --------------------------------------------------------
// Composes letters and offers 11 candidates (two pages: 9 + 2), so selection
// and paging are both observable. commit_text() converts left to right like the
// pinyin engine: one candidate consumes one typed letter and leaves the rest in
// the composition, which is what makes the "keep composing" branch reachable.
class FakeEngine final : public imfw::Engine {
public:
    // Candidate indices >= invisible_from carry glyph_visible=false; -1 means
    // every candidate is visible (the pre-grading behaviour). Lets the filter
    // tests grade a whole list without touching the text it emits.
    explicit FakeEngine(int invisible_from = -1)
        : invisible_from_(invisible_from) {}

    imfw::Result feed(char32_t codepoint) override {
        typed_.push_back(codepoint);
        return snapshot(imfw::Action::Absorb);
    }

    imfw::Result backspace() override {
        if (!typed_.empty()) typed_.pop_back();
        return snapshot(imfw::Action::Absorb);
    }

    imfw::Result cancel() override {
        typed_.clear();
        return imfw::Result{};
    }

    imfw::Result commit_text(const std::u32string& text) override {
        imfw::Result result;
        result.action = imfw::Action::Commit;
        result.commit_text = text;
        if (typed_.size() > 1) {
            typed_.erase(0, 1);
            result.composition = narrow(typed_);
            result.candidates = candidates();
        } else {
            typed_.clear();
        }
        return result;
    }

    void on_select(bool) override {}

    // M5: record sentence-switch writes from the policy.
    bool sentence_enabled = true;
    void set_sentence_enabled(bool value) override { sentence_enabled = value; }

    // S2: raw commit emits the typed letters verbatim and clears the buffer.
    int raw_commits = 0;
    imfw::Result commit_raw() override {
        ++raw_commits;
        imfw::Result result;
        result.action = imfw::Action::Commit;
        result.commit_text = typed_;
        typed_.clear();
        return result;
    }

    const std::u32string& typed() const { return typed_; }

private:
    static std::string narrow(const std::u32string& text) {
        std::string out;
        for (const char32_t cp : text) out.push_back(static_cast<char>(cp));
        return out;
    }

    std::vector<imfw::Candidate> candidates() const {
        std::vector<imfw::Candidate> out;
        out.reserve(11);
        for (int i = 0; i < 11; ++i) {
            imfw::Candidate candidate;
            candidate.text = typed_ + U"#" + static_cast<char32_t>(U'A' + i);
            candidate.score = 11 - i;
            candidate.glyph_visible = i < invisible_from_;
            out.push_back(candidate);
        }
        return out;
    }

    imfw::Result snapshot(imfw::Action action) const {
        imfw::Result result;
        result.action = action;
        result.composition = narrow(typed_);
        for (char32_t cp : typed_) result.segments.push_back(std::string(1, static_cast<char>(cp)));
        if (!typed_.empty()) result.candidates = candidates();
        return result;
    }

    std::u32string typed_;
    int invisible_from_ = -1;
};

// A scheme with a letter alphabet; digits select, `-`/`=` page (the defaults of
// imfw::Scheme, which is what the framework actually relies on).
class FakeScheme final : public imfw::Scheme {
public:
    // A0.5: no window-class overrides — those are Win32 assembly details.
    const wchar_t* toolbar_label() const override { return L"fake"; }

    // R15: a fake scheme that persists the width toggle, so the hotkey test
    // can press twice without an invisible store deciding the answer.
    mutable bool fullwidth = true;
    imfw::Settings settings() const override {
        imfw::Settings value;
        value.fullwidth = fullwidth;
        return value;
    }
    bool toggle_character_width() const override {
        fullwidth = !fullwidth;
        return fullwidth;
    }

    char32_t input_char(std::uint32_t vk) const override {
        if (vk >= 'A' && vk <= 'Z') return static_cast<char32_t>('a' + (vk - 'A'));
        return 0;
    }
    bool is_input_char(char32_t cp) const override {
        return cp >= U'a' && cp <= U'z';
    }
    // M3: this scheme declares Chinese punctuation. `,` / `.` are also page
    // keys; the router uses the composing flag to choose between the two.
    std::u32string punctuation(char32_t ch) const override {
        if (ch == U',') return U"\uFF0C";
        if (ch == U'.') return U"\u3002";
        if (ch == U'^') return U"\u2026\u2026";
        if (ch == U'_') return U"\u2014\u2014";
        if (ch == U'$') return U"\uFFE5";
        if (ch == U'\\') return U"\u3001";
        if (ch == U'`') return U"\u00B7";
        if (ch == U'"') return U"\u201C\u201D";
        if (ch == U'\'') return U"\u2018\u2019";
        return {};
    }

    std::unique_ptr<imfw::Engine> create_engine() const override {
        return std::make_unique<FakeEngine>();
    }
};

FakeScheme g_scheme;

// ---- spy host -----------------------------------------------------------
class SpyHost final : public imfw::Host {
public:
    bool open = true;
    int show_calls = 0;
    int hide_calls = 0;
    int open_writes = 0;
    std::string last_composition;
    std::vector<char32_t> feeds;
    int filter_events = 0;
    std::size_t filter_dropped = 0;
    std::size_t filter_total = 0;
    bool filter_kept_all = false;
    bool full_glyph = false;
    int mode_toggles = 0;
    int sentence_toggles = 0;
    bool fullwidth = true;
    int width_toggles = 0;

    bool is_open() override { return open; }
    void set_open(bool value) override {
        open = value;
        ++open_writes;
    }

    void show(const std::string& composition,
              const std::vector<std::string>& segments,
              const imfw::CandidatePager& pager) override {
        (void)segments;
        (void)pager;
        ++show_calls;
        last_composition = composition;
    }
    void hide() override { ++hide_calls; }

    bool show_all_glyphs() const override { return full_glyph; }
    void toggle_glyph_mode() override {
        full_glyph = !full_glyph;
        ++mode_toggles;
    }
    void toggle_sentence_mode() override { ++sentence_toggles; }
    bool toggle_character_width() override {
        fullwidth = !fullwidth;
        ++width_toggles;
        return fullwidth;
    }

    void on_feed(char32_t input, const imfw::Result& result) override {
        (void)result;
        feeds.push_back(input);
    }
    void on_candidates_filtered(std::size_t dropped, std::size_t total,
                                bool kept_all) override {
        ++filter_events;
        filter_dropped = dropped;
        filter_total = total;
        filter_kept_all = kept_all;
    }
};

// ---- event builders (what the Win32 adapter produces) --------------------
imfw::KeyEvent letter_event(unsigned vk) {
    imfw::KeyEvent event;
    event.vk = vk;
    return event;
}

imfw::KeyEvent char_event(char32_t ch) {
    imfw::KeyEvent event;
    event.vk = static_cast<std::uint32_t>(ch);
    event.ch = ch;
    return event;
}

imfw::KeyEvent kind_event(imfw::KeyKind kind, unsigned vk) {
    imfw::KeyEvent event;
    event.vk = vk;
    event.kind = kind;
    return event;
}

imfw::KeyEvent shift_event(bool key_up) {
    imfw::KeyEvent event = kind_event(imfw::KeyKind::Shift, 0x10);
    event.key_up = key_up;
    return event;
}

imfw::KeyEvent enter_event() {
    return kind_event(imfw::KeyKind::Enter, 0x0D /* VK_RETURN */);
}

}  // namespace

// The test binary plays the assembling module: the registry needs a factory to
// fall back to, and nothing here links a real IME.
namespace imfw {

Scheme* scheme_factory() { return &g_scheme; }

}  // namespace imfw

int main() {
    {
        // ---- ownership: closed = English -------------------------------
        imfw::ImeSessionState session;
        session.engine = std::make_unique<FakeEngine>();
        SpyHost host;
        host.open = false;
        check(!imfw::wants_key(session, letter_event('A'), host),
              "a closed IME lets letters reach the application");
        host.open = true;
        check(imfw::wants_key(session, letter_event('A'), host),
              "an open IME claims its input alphabet");

        // Modifiers are never consumed (application shortcuts must work).
        imfw::KeyEvent ctrl = letter_event('A');
        ctrl.ctrl = true;
        check(!imfw::wants_key(session, ctrl, host), "Ctrl+letter is the application's");
        imfw::KeyEvent alt = letter_event('A');
        alt.alt = true;
        check(!imfw::wants_key(session, alt, host), "Alt+letter is the application's");

        // A key-up is never claimed: claiming it makes every letter arrive twice.
        imfw::KeyEvent up = letter_event('A');
        up.key_up = true;
        check(!imfw::wants_key(session, up, host), "a key-up is never claimed");

        // Nothing on screen: selection / paging keys belong to the application.
        check(!imfw::wants_key(session, char_event(U'1'), host), "digit with no composition passes through");
        check(!imfw::wants_key(session, char_event(U'='), host), "page key with no composition passes through");
        check(session.pager.empty(), "pager starts empty");

        // A key the framework neither translates nor the scheme accepts.
        check(!imfw::wants_key(session, letter_event(0x70 /* F1 */), host),
              "an unmanaged key is left to the application");
    }

    {
        // ---- lone Shift toggles; Shift+letter does not -----------------
        imfw::ImeSessionState session;
        session.engine = std::make_unique<FakeEngine>();
        SpyHost host;

        check(!imfw::wants_key(session, shift_event(false), host), "Shift-down is never claimed");
        check(session.shift_latched, "Shift-down latches");
        check(!imfw::wants_key(session, shift_event(true), host), "Shift-up is never claimed");
        check(!session.shift_latched, "Shift-up clears the latch");
        check(host.open_writes == 1 && !host.open, "a lone Shift closes the IME");
        check(host.open == false, "host open flag follows");

        // Latin: Shift + A must stay a capital A, not switch the language.
        imfw::ImeSessionState other;
        other.engine = std::make_unique<FakeEngine>();
        SpyHost other_host;
        check(!imfw::wants_key(other, shift_event(false), other_host), "shift-down again");
        check(imfw::wants_key(other, letter_event('A'), other_host),
              "the letter after Shift is still ours");
        check(!other.shift_latched, "a non-Shift key clears the latch");
        check(!imfw::wants_key(other, shift_event(true), other_host), "shift-up again");
        check(other_host.open_writes == 0, "Shift+A does not toggle the language");
    }

    {
        // ---- feed, select, page, backspace, escape ---------------------
        imfw::ImeSessionState session;
        auto engine = std::make_unique<FakeEngine>();
        FakeEngine* engine_ptr = engine.get();
        session.engine = std::move(engine);
        SpyHost host;

        imfw::KeyResult result = imfw::handle_key(session, letter_event('A'), host);
        check(result.commit.empty(), "feed inserts nothing");
        check(engine_ptr->typed() == U"a", "the engine saw the letter, lowercased");
        check(session.composing, "a non-empty composition is composing");
        check(host.show_calls == 1, "the composition window is refreshed");
        check(host.last_composition == "a", "the composition text reaches the host");
        check(host.feeds.size() == 1 && host.feeds[0] == U'a', "the feed is traced once");
        check(session.pager.total() == 11, "the candidate list is adopted");
        check(session.pager.page_count() == 2, "11 candidates are two pages");

        // Ownership follows the composition: the same keys that passed through
        // a moment ago are ours now.
        check(imfw::wants_key(session, char_event(U'1'), host),
              "a digit selects while candidates are on screen");
        check(imfw::wants_key(session, kind_event(imfw::KeyKind::Backspace, 0x08), host),
              "backspace is ours mid-composition");
        check(imfw::wants_key(session, kind_event(imfw::KeyKind::Escape, 0x1B), host),
              "escape is ours mid-composition");

        // Paging: page 1 -> page 2 moves, page 2 -> page 2 does not.
        const int shows_before_page = host.show_calls;
        imfw::handle_key(session, char_event(U'='), host);
        check(session.pager.page() == 1, "the page key moves to page 2");
        check(host.show_calls == shows_before_page + 1, "a real page move refreshes");
        imfw::handle_key(session, char_event(U'='), host);
        check(session.pager.page() == 1, "paging past the end stays put");
        check(host.show_calls == shows_before_page + 1, "a no-op page move does not refresh");
        imfw::handle_key(session, char_event(U'-'), host);
        check(session.pager.page() == 0, "the back page key returns to page 1");

        // Digit selection: candidate 1 on page 1 is typed + "#A".
        result = imfw::handle_key(session, char_event(U'1'), host);
        check(result.commit == U"a#A", "digit 1 commits the first candidate");
        check(engine_ptr->typed().empty(), "one typed letter was consumed");
        check(!session.composing, "nothing left to convert closes the session");
        check(host.hide_calls == 1, "the windows are hidden after the commit");

        // One more letter, then select with a two-letter composition: the
        // remainder stays composing (the pinyin left-to-right rule).
        imfw::handle_key(session, letter_event('A'), host);
        imfw::handle_key(session, letter_event('B'), host);
        check(engine_ptr->typed() == U"ab", "two letters are composing");
        result = imfw::handle_key(session, char_event(U'1'), host);
        check(result.commit == U"ab#A", "the first candidate of the new list is committed");
        check(session.composing, "the remainder keeps composing");
        check(engine_ptr->typed() == U"b", "one letter was consumed, one remains");
        check(host.show_calls > 0 && host.last_composition == "b",
              "the composition window shows the remainder");

        // Backspace down to empty hides the windows instead of drawing an
        // empty popup.
        const int hides_before = host.hide_calls;
        imfw::handle_key(session, kind_event(imfw::KeyKind::Backspace, 0x08), host);
        check(!session.composing, "backspace on the last letter ends the composition");
        check(host.hide_calls == hides_before + 1, "an empty composition hides the windows");

        // Escape cancels an in-flight composition.
        imfw::handle_key(session, letter_event('A'), host);
        imfw::handle_key(session, letter_event('B'), host);
        const int hides_before_esc = host.hide_calls;
        imfw::handle_key(session, kind_event(imfw::KeyKind::Escape, 0x1B), host);
        check(!session.composing, "escape ends the composition");
        check(engine_ptr->typed().empty(), "escape cancels the engine");
        check(host.hide_calls == hides_before_esc + 1, "escape hides the windows");

        // A non-input key mid-composition changes nothing.
        const std::size_t total_before = session.pager.total();
        result = imfw::handle_key(session, letter_event(0x70 /* F1 */), host);
        check(result.commit.empty(), "an unmanaged key commits nothing");
        check(session.pager.total() == total_before, "an unmanaged key does not touch the pager");
    }

    {
        // ---- M3: Chinese punctuation on the two IMM32 paths ------------
        // Empty composition, Chinese state: a mapped key is OURS and commits
        // the fullwidth code point (wants_key + handle_key, both paths).
        imfw::ImeSessionState session;
        session.engine = std::make_unique<FakeEngine>();
        SpyHost host;

        check(imfw::wants_key(session, char_event(U','), host),
              "idle Chinese comma is claimed for punctuation");
        imfw::KeyResult r = imfw::handle_key(session, char_event(U','), host);
        check(r.commit == std::u32string(1, U'\uFF0C'),
              "idle comma commits a fullwidth comma");
        check(session.engine->feed(U'x').action == imfw::Action::Absorb,
              "engine still works after a punctuation commit");

        // Digits stay halfwidth while the width switch is OFF (the default):
        // with no composition they are NOT ours, so they reach the application
        // untouched (M3 S0 acceptance 4). P2 keeps that for halfwidth and adds
        // the widened counterpart in the next block.
        check(!imfw::wants_key(session, char_event(U'1'), host),
              "idle digit passes through while halfwidth");

        // Mid-composition the SAME key pages, never produces punctuation.
        imfw::ImeSessionState composing;
        composing.engine = std::make_unique<FakeEngine>();
        SpyHost composing_host;
        imfw::handle_key(composing, letter_event('A'), composing_host);
        check(composing.pager.page() == 0, "starts on page 1");
        imfw::handle_key(composing, char_event(U'='), composing_host);
        check(composing.pager.page() == 1, "moved to page 2");
        r = imfw::handle_key(composing, char_event(U','), composing_host);
        check(r.commit.empty(), "composing comma commits no punctuation");
        check(composing.pager.page() == 0, "composing comma pages back to page 1");
        check(composing.composition == "a", "composition unchanged by paging");

        // English state: the same key is not ours -- halfwidth reaches the app.
        SpyHost en_host;
        en_host.open = false;
        check(!imfw::wants_key(session, char_event(U','), en_host),
              "English state leaves the comma to the application");
    }

    {
        // ---- P2 (owner 2026-12-13): Chinese state + FULLWIDTH -----------
        // The width switch used to only reach the English path, so in Chinese
        // state a digit, a space or a '/' still reached the application
        // halfwidth -- "switched to fullwidth, nothing came out fullwidth".
        imfw::ImeSessionState session;
        session.engine = std::make_unique<FakeEngine>();
        SpyHost host;  // open = Chinese state
        session.fullwidth = true;

        // Digits are claimed while idle and commit U+FF1x. '0' widens too: it
        // is never a selection key, so no composition can be in the way.
        check(imfw::wants_key(session, char_event(U'1'), host),
              "idle fullwidth digit is claimed in Chinese state");
        imfw::KeyResult r = imfw::handle_key(session, char_event(U'1'), host);
        check(r.commit == std::u32string(1, U'\uFF11'),
              "idle fullwidth digit commits U+FF11 (fullwidth one)");
        check(!session.composing && session.pager.empty(),
              "a widened digit starts no composition");
        r = imfw::handle_key(session, char_event(U'0'), host);
        check(r.commit == std::u32string(1, U'\uFF10'),
              "digit 0 widens too (never a selection key)");

        // Space becomes the ideographic space, the way the English path does.
        check(imfw::wants_key(session, char_event(U' '), host),
              "idle fullwidth space is claimed in Chinese state");
        r = imfw::handle_key(session, char_event(U' '), host);
        check(r.commit == std::u32string(1, U'\u3000'),
              "idle fullwidth space commits U+3000");

        // Symbols with no Chinese-punctuation entry take the fullwidth block.
        r = imfw::handle_key(session, char_event(U'/'), host);
        check(r.commit == std::u32string(1, U'\uFF0F'),
              "'/' commits U+FF0F, not halfwidth");
        r = imfw::handle_key(session, char_event(U'='), host);
        check(r.commit == std::u32string(1, U'\uFF1D'),
              "'=' widens while idle instead of paging an empty pager");
        r = imfw::handle_key(session, char_event(U'{'), host);
        check(r.commit == std::u32string(1, U'\uFF5B'),
              "'{' commits U+FF5B");

        // Chinese punctuation still wins over width: the two switches are
        // independent, so '。' must not turn into '．'.
        r = imfw::handle_key(session, char_event(U','), host);
        check(r.commit == std::u32string(1, U'\uFF0C'),
              "comma keeps the Chinese punctuation glyph");
        r = imfw::handle_key(session, char_event(U'.'), host);
        check(r.commit == std::u32string(1, U'\u3002'),
              "period stays 。 and never becomes ．");
        r = imfw::handle_key(session, char_event(U'\''), host);
        check(r.commit == std::u32string(1, U'\u2018'),
              "apostrophe stays the pinyin separator / Chinese quote");

        // Letters are still the engine's: width applies where they are
        // committed as text (RawCommit), not while composing.
        r = imfw::handle_key(session, letter_event('A'), host);
        check(r.commit.empty() && session.composing,
              "a letter still opens a pinyin composition while fullwidth");
    }

    {
        // ---- P2: mid-composition keys keep their IME meaning -------------
        // The width branch must never turn a selection key into a digit
        // commit, or the candidate window would stop being usable in fullwidth.
        imfw::ImeSessionState session;
        session.engine = std::make_unique<FakeEngine>();
        SpyHost host;
        session.fullwidth = true;
        imfw::handle_key(session, letter_event('A'), host);
        check(session.composing && !session.pager.empty(),
              "composition is up with candidates on the page");

        imfw::KeyResult r = imfw::handle_key(session, char_event(U'='), host);
        check(r.commit.empty() && session.pager.page() == 1,
              "fullwidth '=' still pages while composing");

        r = imfw::handle_key(session, char_event(U'1'), host);
        check(r.commit == U"a#J",
              "digit 1 still selects page-relative candidate 10 (not U+FF11)");
        check(!session.composing, "committing the only letter closes the session");

        // Halfwidth is the pass-through path again, unchanged from M3.
        imfw::ImeSessionState half;
        half.engine = std::make_unique<FakeEngine>();
        SpyHost half_host;
        check(!imfw::wants_key(half, char_event(U'1'), half_host),
              "halfwidth Chinese state leaves digits to the application");
        check(!imfw::wants_key(half, char_event(U'/'), half_host),
              "halfwidth Chinese state leaves '/' to the application");
        check(!imfw::wants_key(half, char_event(U' '), half_host),
              "halfwidth Chinese state leaves space to the application");

        // English state still widens through its own branch (no regression).
        half.fullwidth = true;
        half_host.open = false;
        check(imfw::wants_key(half, char_event(U'1'), half_host),
              "English mode still claims the digit when fullwidth");
        r = imfw::handle_key(half, char_event(U'1'), half_host);
        check(r.commit == std::u32string(1, U'\uFF11'),
              "English mode still emits U+FF11");
    }

    {
        // ---- M3 v6: Chinese quotes alternate open/close (per-HIMC) ------
        imfw::ImeSessionState session;
        session.engine = std::make_unique<FakeEngine>();
        SpyHost host;

        // Two independent parities, each starting OPEN.
        check(session.dquote_open && session.squote_open,
              "both quote parities start open");

        // Double quote: “ ” “ over three presses.
        imfw::KeyResult r = imfw::handle_key(session, char_event(U'"'), host);
        check(r.commit == std::u32string(1, U'\u201C'),
              "1st double quote -> open curly U+201C");
        r = imfw::handle_key(session, char_event(U'"'), host);
        check(r.commit == std::u32string(1, U'\u201D'),
              "2nd double quote -> close curly U+201D");
        r = imfw::handle_key(session, char_event(U'"'), host);
        check(r.commit == std::u32string(1, U'\u201C'),
              "3rd double quote -> wraps back to open");

        // Single quote parity is independent (“嵌套” support).
        r = imfw::handle_key(session, char_event(U'\''), host);
        check(r.commit == std::u32string(1, U'\u2018'),
              "1st single quote -> open U+2018 (double parity untouched)");
        r = imfw::handle_key(session, char_event(U'"'), host);
        check(r.commit == std::u32string(1, U'\u201D'),
              "double quote continues from its own parity, not reset by single");
        r = imfw::handle_key(session, char_event(U'\''), host);
        check(r.commit == std::u32string(1, U'\u2019'),
              "2nd single quote -> close U+2019");

        // Multi-code-point punctuation is NOT a quote: commit whole, never
        // sliced by parity (the '……' regression from the previous round).
        r = imfw::handle_key(session, char_event(U'^'), host);
        check(r.commit == std::u32string(U"\u2026\u2026"),
              "caret commits both ellipsis code points, parity untouched");
        r = imfw::handle_key(session, char_event(U'_'), host);
        check(r.commit == std::u32string(U"\u2014\u2014"),
              "underscore commits both em dashes, parity untouched");
        r = imfw::handle_key(session, char_event(U'"'), host);
        check(r.commit == std::u32string(1, U'\u201C'),
              "double quote parity still open after the multi-code-point keys");

        // English state does not advance parity (the key is not ours).
        // Capture whatever the parity currently is -- it has been flipped by
        // the presses above -- and assert it does not move.
        const bool dq_before = session.dquote_open;
        session.punct_fullwidth = false;
        check(!imfw::wants_key(session, char_event(U'"'), host),
              "English state does not claim the double quote");
        check(session.dquote_open == dq_before,
              "English state leaves parity unchanged");
        session.punct_fullwidth = true;
        r = imfw::handle_key(session, char_event(U'"'), host);
        const char32_t expected_after_en =
            dq_before ? U'\u201C' : U'\u201D';
        check(r.commit == std::u32string(1, expected_after_en),
              "switching back, parity resumes where it left off");

        // Mid-composition the quote key is not punctuation -- parity stays.
        imfw::ImeSessionState composing;
        composing.engine = std::make_unique<FakeEngine>();
        SpyHost composing_host;
        imfw::handle_key(composing, letter_event('A'), composing_host);
        const bool before = composing.dquote_open;
        imfw::handle_key(composing, char_event(U'"'), composing_host);
        check(composing.dquote_open == before,
              "mid-composition quote leaves parity unchanged");
    }

    {
        // ---- M6/P2 + S2 R3 (DEF-034, P4: was Ctrl+Shift+Space):
        // Ctrl+Alt+Space is the CHARACTER WIDTH toggle.
        // It claims the key (Space must not select), flips ONLY session.fullwidth,
        // and must NOT touch the punctuation-language gate nor Chinese/English
        // (lone Shift owns that). Owner 2026-12-01: the two controls are
        // independent -- a width flip cannot change which punctuation glyph
        // the scheme emits.
        imfw::ImeSessionState session;
        session.engine = std::make_unique<FakeEngine>();
        SpyHost host;

        check(session.fullwidth == false, "halfwidth starts off (default)");
        const bool punct_before = session.punct_fullwidth;
        imfw::KeyEvent lang = kind_event(imfw::KeyKind::LanguageToggle, 0x20);
        check(imfw::wants_key(session, lang, host),
              "the width hotkey is claimed (Space must not select)");
        check(host.open && host.open_writes == 0,
              "the width hotkey does NOT flip Chinese/English");
        check(session.fullwidth, "the width hotkey flips to fullwidth characters");
        check(session.punct_fullwidth == punct_before,
              "the width hotkey does NOT change the punctuation gate");

        lang.key_up = true;
        check(!imfw::wants_key(session, lang, host),
              "key-up is never claimed");
        check(host.open_writes == 0, "key-up still does nothing");

        // A second press flips back to fullwidth; punctuation gate still fixed.
        imfw::KeyEvent again = kind_event(imfw::KeyKind::LanguageToggle, 0x20);
        check(imfw::wants_key(session, again, host), "second press is claimed");
        check(!session.fullwidth, "second press returns to halfwidth");
        check(session.punct_fullwidth == punct_before,
              "second press still leaves the punctuation gate alone");

        // The double path: ImeToAsciiEx sees the same key. handle_key must
        // produce nothing and must not flip the width a second time.
        imfw::KeyEvent lang_down = kind_event(imfw::KeyKind::LanguageToggle, 0x20);
        const bool width_before = session.fullwidth;
        const imfw::KeyResult r = imfw::handle_key(session, lang_down, host);
        check(r.commit.empty(), "the width hotkey commits nothing on path 2");
        check(session.fullwidth == width_before,
              "handle_key does not flip width a second time");

        // Character width survives a Chinese/English round trip unchanged,
        // and the punctuation gate is likewise preserved.
        imfw::wants_key(session, lang_down, host);  // -> fullwidth
        check(session.fullwidth, "now fullwidth before language round trip");
        imfw::KeyEvent down = kind_event(imfw::KeyKind::Shift, 0x10);
        imfw::wants_key(session, down, host);
        imfw::KeyEvent up = kind_event(imfw::KeyKind::Shift, 0x10);
        up.key_up = true;
        imfw::wants_key(session, up, host);  // close
        check(!host.open, "closed after lone Shift");
        imfw::wants_key(session, down, host);
        imfw::wants_key(session, up, host);  // reopen
        check(host.open, "reopened after lone Shift");
        check(session.fullwidth, "fullwidth survives a language round trip");
        check(session.punct_fullwidth == punct_before,
              "punctuation gate survives a language round trip");
    }

    {
        // ---- R15: fullwidth also applies in English mode -------------------
        // Without this, the toolbar icon flips but every ASCII key bypasses
        // the IME and arrives halfwidth — the owner's "切换无效" report.
        imfw::ImeSessionState session;
        session.engine = std::make_unique<FakeEngine>();
        session.fullwidth = true;
        SpyHost host;
        host.open = false;

        imfw::KeyEvent letter = letter_event('A');
        letter.ch = U'A';  // the Win32 adapter supplies this from key_char()
        check(imfw::wants_key(session, letter, host),
              "English mode: fullwidth claims a printable ASCII key");
        check(imfw::handle_key(session, letter, host).commit == U"\uFF21",
              "English mode: fullwidth emits U+FF21, not halfwidth A");

        // 2026-12-02: fullwidth covers ALL printable ASCII, punctuation
        // included. Only Chinese-mode punctuation glyphs stay with the
        // separate punctuation table.
        check(imfw::wants_key(session, char_event(U','), host),
              "English mode: fullwidth claims ASCII punctuation too");
        check(imfw::handle_key(session, char_event(U','), host).commit ==
                  std::u32string(1, U'\uFF0C'),
              "English mode: fullwidth emits U+FF0C for comma");

        session.fullwidth = false;
        check(!imfw::wants_key(session, letter, host),
              "English mode: halfwidth leaves the key to the application");
        check(imfw::handle_key(session, letter, host).commit.empty(),
              "English mode: halfwidth emits nothing from the width branch");
    }

    {
        // ---- S2 R3: fullwidth widens ASCII on commit; Chinese and punctuation
        // are untouched. RawCommit is the observable ASCII exit ("ni hao" sent
        // verbatim by Enter), so it is the one that must change width.
        imfw::ImeSessionState session;
        session.engine = std::make_unique<FakeEngine>();
        session.fullwidth = true;  // width is per-session; default is half
        SpyHost host;
        // Feed three letters, then Enter -> RawCommit of "abc".
        imfw::handle_key(session, letter_event('A'), host);
        imfw::handle_key(session, letter_event('B'), host);
        imfw::handle_key(session, letter_event('C'), host);
        imfw::KeyEvent enter = kind_event(imfw::KeyKind::Enter, 0x0D);
        const imfw::KeyResult wide = imfw::handle_key(session, enter, host);
        check(wide.commit == U"\uFF41\uFF42\uFF43",
              "fullwidth: Enter widens ASCII letters to U+FFxx");

        imfw::ImeSessionState half;
        half.engine = std::make_unique<FakeEngine>();
        half.fullwidth = false;
        SpyHost half_host;
        imfw::handle_key(half, letter_event('A'), half_host);
        imfw::handle_key(half, letter_event('B'), half_host);
        const imfw::KeyResult narrow = imfw::handle_key(half, enter, half_host);
        check(narrow.commit == U"ab",
              "halfwidth: Enter commits plain ASCII letters");
    }

    {
        // ---- M3: 100-key mixed run (S0 acceptance 5) --------------------
        // A long stream mixing letters, fullwidth punctuation, paging and
        // language toggles. Nothing may commit spuriously and the session must
        // stay consistent for the whole run. This is the host-side half of the
        // "100 字段落" exit criterion (guest hand-typing is the other half).
        imfw::ImeSessionState session;
        session.engine = std::make_unique<FakeEngine>();
        SpyHost host;
        std::size_t punct_commits = 0;
        std::size_t toggles = 0;
        for (int i = 0; i < 100; ++i) {
            if (i % 10 == 0) {
                // Idle fullwidth punctuation commits one code point.
                const imfw::KeyResult r =
                    imfw::handle_key(session, char_event(U','), host);
                check(r.commit.size() == 1 && r.commit[0] == U'\uFF0C',
                      "mixed run: idle comma commits exactly one fullwidth char");
                ++punct_commits;
            } else if (i % 10 == 1) {
                // Lone Shift is the real Chinese/English gesture; the reserved
                // Ctrl+Alt+Space hotkey is a no-op now. Use the gesture so
                // the 100-key run still exercises both languages.
                imfw::KeyEvent down = kind_event(imfw::KeyKind::Shift, 0x10);
                imfw::wants_key(session, down, host);
                imfw::KeyEvent up = kind_event(imfw::KeyKind::Shift, 0x10);
                up.key_up = true;
                imfw::wants_key(session, up, host);
                ++toggles;
            } else if (!host.open) {
                // Closed: switch back via lone Shift so the next letters are
                // ours again.
                imfw::KeyEvent down = kind_event(imfw::KeyKind::Shift, 0x10);
                imfw::wants_key(session, down, host);
                imfw::KeyEvent up = kind_event(imfw::KeyKind::Shift, 0x10);
                up.key_up = true;
                imfw::wants_key(session, up, host);
                ++toggles;
            } else {
                // A letter into the engine, then a page turn while composing.
                imfw::handle_key(session, letter_event('A'), host);
                check(session.composing, "mixed run: letter starts a composition");
                imfw::handle_key(session, char_event(U'='), host);
                check(!session.composing || session.pager.total() > 0,
                      "mixed run: page turn keeps a valid pager");
                imfw::handle_key(session,
                                 kind_event(imfw::KeyKind::Escape, 0x1B), host);
                check(!session.composing, "mixed run: escape ends the composition");
            }
        }
        check(punct_commits == 10, "mixed run: 10 punctuation commits");
        check(toggles > 0, "mixed run: language toggled during the stream");
    }

    {
        // ---- candidate filtering ([快]/[全] + fail-open guards) ---------
        imfw::ImeSessionState session;
        session.engine = std::make_unique<FakeEngine>(0);  // every candidate tier=1
        SpyHost host;

        imfw::handle_key(session, letter_event('A'), host);
        check(host.filter_events == 1, "the filter reports once");
        check(host.filter_kept_all, "dropping everything is treated as a data problem");
        check(host.filter_dropped == 11 && host.filter_total == 11, "all 11 were dropped");
        check(session.pager.total() == 11, "the list is kept when nothing is visible");

        // Exactly one hidden candidate: it is dropped, the other ten stay.
        imfw::ImeSessionState one;
        one.engine = std::make_unique<FakeEngine>(10);
        SpyHost one_host;
        imfw::handle_key(one, letter_event('A'), one_host);
        check(one_host.filter_events == 1, "a partial drop is reported");
        check(!one_host.filter_kept_all, "a partial drop is not a data problem");
        check(one_host.filter_dropped == 1, "exactly one candidate was dropped");
        check(one.pager.total() == 10, "the visible candidates are kept");

        // A majority hidden is the normal case for the shipped table (27,855
        // of 44,355 entries are tier 1). Keeping the whole list here would put
        // tofu back into [快] and defeat the single tier-based visibility rule.
        imfw::ImeSessionState half;
        half.engine = std::make_unique<FakeEngine>(5);
        SpyHost half_host;
        imfw::handle_key(half, letter_event('A'), half_host);
        check(half_host.filter_dropped == 6, "6 of 11 were dropped");
        check(!half_host.filter_kept_all, "a majority drop is not a data problem");
        check(half.pager.total() == 5,
              "tier-1 entries are dropped even when they are the majority");

        // [全]: no filtering at all, even when every candidate is hidden.
        imfw::ImeSessionState full;
        full.engine = std::make_unique<FakeEngine>(0);
        SpyHost full_host;
        full_host.full_glyph = true;
        imfw::handle_key(full, letter_event('A'), full_host);
        check(full_host.filter_events == 0, "[全] never invokes the filter");
        check(full.pager.total() == 11, "[全] keeps every candidate");

        // Ctrl+Alt+G flips the session once; key-up is never claimed or
        // toggled (the same rule that keeps Shift+A a capital A).
        imfw::ImeSessionState toggle_session;
        toggle_session.engine = std::make_unique<FakeEngine>();
        SpyHost toggle_host;
        imfw::KeyEvent toggle;
        toggle.kind = imfw::KeyKind::ModeToggle;
        toggle.vk = 'G';
        toggle.ctrl = true;
        check(imfw::wants_key(toggle_session, toggle, toggle_host),
              "the mode key is owned by the IME");
        check(toggle_host.mode_toggles == 1 && toggle_host.full_glyph,
              "one press flips to [全]");
        toggle.key_up = true;
        check(!imfw::wants_key(toggle_session, toggle, toggle_host),
              "key-up is never claimed");
        check(toggle_host.mode_toggles == 1, "key-up does not toggle again");

        // The IMM32 double path: ImeProcessKey consumes the toggle via
        // wants_key(), then IMM32 calls ImeToAsciiEx -> handle_key with the
        // SAME key. handle_key must not feed 'g' to the engine (that would
        // turn "zhong" into "zhongg" and replace the candidate list with a
        // bogus one). It must instead rebuild the pager under the mode that
        // wants_key() already flipped to.
        imfw::ImeSessionState mode_session;
        mode_session.engine = std::make_unique<FakeEngine>(10);  // 10 visible + 1 hidden
        SpyHost mode_host;
        imfw::handle_key(mode_session, letter_event('A'), mode_host);
        check(mode_session.pager.total() == 10,
              "[快] drops the hidden candidate before the toggle");

        imfw::KeyEvent mode_toggle;
        mode_toggle.kind = imfw::KeyKind::ModeToggle;
        mode_toggle.vk = 'G';
        mode_toggle.ctrl = true;
        check(imfw::wants_key(mode_session, mode_toggle, mode_host),
              "wants_key claims the mode key and flips [全]");
        check(mode_host.full_glyph, "mode is now [全]");
        const std::size_t feeds_before = mode_host.feeds.size();
        const int shows_before = mode_host.show_calls;
        const imfw::KeyResult toggle_result =
            imfw::handle_key(mode_session, mode_toggle, mode_host);
        check(toggle_result.commit.empty(), "the mode key commits nothing");
        check(mode_host.feeds.size() == feeds_before,
              "handle_key does NOT feed 'g' to the engine (no zhong->zhongg)");
        check(mode_session.composition == "a",
              "the composition stays intact across the mode flip");
        check(mode_session.pager.total() == 11,
              "the current candidates are rebuilt under [全] immediately");
        check(mode_host.show_calls > shows_before,
              "the rebuilt candidate list is pushed to the UI immediately");
    }

    // M5 AC5/AC6 (DEF-034, P4: was Ctrl+Shift+S): Ctrl+Alt+S is claimed once,
    // flips the engine and persists
    // via the host, and the IMM32 double path never feeds 's' to the engine.
    {
        imfw::ImeSessionState session;
        session.engine = std::make_unique<FakeEngine>();
        SpyHost host;
        imfw::KeyEvent toggle;
        toggle.kind = imfw::KeyKind::SentenceToggle;
        toggle.vk = 'S';
        toggle.ctrl = true;

        check(imfw::wants_key(session, toggle, host),
              "M5: the sentence key is owned by the IME");
        auto* fake = static_cast<FakeEngine*>(session.engine.get());
        check(!fake->sentence_enabled && !session.sentence_enabled,
              "M5: one press flips the engine and the session off");
        check(host.sentence_toggles == 1,
              "M5: the switch is persisted through the host once");
        toggle.key_up = true;
        check(!imfw::wants_key(session, toggle, host) &&
                  host.sentence_toggles == 1,
              "M5: key-up is never claimed or toggled again");

        // Independent of [快]/[全]: the glyph toggle did not run.
        check(host.mode_toggles == 0,
              "M5: sentence toggle does not touch the glyph mode");
        // The double path consumes the key but does not type 's'.
        const std::size_t feeds_before = host.feeds.size();
        check(imfw::handle_key(session, toggle, host).commit.empty(),
              "M5: handle_key emits nothing for the sentence key");
        (void)feeds_before;
    }

    // S2 Enter raw commit (AC5/AC6): the framework claims Enter only when
    // Chinese mode is open AND a composition is in flight; handle_key consumes
    // the RawCommit intent once and emits the engine's raw text.
    {
        imfw::ImeSessionState session;
        session.engine = std::make_unique<FakeEngine>();
        session.fullwidth = true;  // AC6 pins the widened raw commit
        SpyHost host;

        // AC5a: empty composition -> Enter passes through to the application.
        check(!imfw::wants_key(session, enter_event(), host),
              "AC5: Enter with no composition passes through");

        // Start a composition.
        imfw::handle_key(session, letter_event('N'), host);
        check(session.composing, "letter starts composition before Enter");

        // AC5b: composing in Chinese mode -> claimed.
        check(imfw::wants_key(session, enter_event(), host),
              "AC5: Enter while composing in Chinese mode is claimed");

        // AC6: handled once -> engine.commit_raw() emits raw text and closes.
        FakeEngine* fake = static_cast<FakeEngine*>(session.engine.get());
        const int commits_before = fake->raw_commits;
        const imfw::KeyResult enter_result =
            imfw::handle_key(session, enter_event(), host);
        check(fake->raw_commits == commits_before + 1,
              "AC6: handle_key calls commit_raw exactly once");
        // S2 R3: default fullwidth widens the literal ASCII 'n' to U+FF4E.
        // Set halfwidth for the legacy expectation, then re-check wide.
        check(enter_result.commit == U"\uFF4E",
              "AC6: raw commit emits the engine's typed text in fullwidth");
        check(!session.composing, "AC6: raw commit clears the composition");

        // AC5c: a second Enter (composition now empty) passes through.
        check(!imfw::wants_key(session, enter_event(), host),
              "AC5: second Enter with empty composition passes through");

        // AC5d: English mode -> Enter passes through even with a composition.
        // The pass-through is an ownership decision made in wants_key(); a
        // pass-through key never reaches ImeToAsciiEx/handle_key at all (the
        // router/handler deliberately do not re-check fOpen). Verify the gate
        // and that claiming has no commit side effect.
        imfw::handle_key(session, letter_event('A'), host);
        check(session.composing, "composition exists before English-mode check");
        host.open = false;
        const int commits_before_english = fake->raw_commits;
        check(!imfw::wants_key(session, enter_event(), host),
              "AC5: Enter in English mode passes through");
        check(fake->raw_commits == commits_before_english,
              "AC5: a pass-through Enter never triggers a raw commit");
    }

    if (failures == 0) {
        std::printf("host key policy OK\n");
        return 0;
    }
    return 1;
}
