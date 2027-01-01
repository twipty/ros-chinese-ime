// imfw — reusable IMM32 input-method framework for ReactOS
// SPDX-License-Identifier: MIT
// See LICENSE and NOTICE.txt at the repository root.
//
// X2-a: process_key() moved out of framework/platform/win32/imm32/imm_entry.cpp
// and renamed handle_key(), with its ownership sibling should_consume_key()
// renamed wants_key(). The bodies are the same decisions in the same order —
// what changed is that the platform calls became imfw::Host calls, so the whole
// file compiles and is tested on the build host (tests/host_key_test.cpp).
//
// The rule that makes this a move instead of a rewrite: **no decision was
// touched.** Every `if` below existed in imm_entry.cpp with the same operands.
// If a branch ever needs to change, it changes here, with a test.
//
// X2-c then took the routing half out of this file: handle_key() now asks
// route_key() (key_route.cpp) what the key means and only decides what to do
// about it. Same decisions, same order — the difference is that "what does '5'
// mean" is answerable without an engine or a host.

#include <imfw/host.hpp>

#include <imfw/character_width.hpp>
#include <imfw/intent.hpp>
#include <imfw/scheme.hpp>

#include <vector>

namespace imfw {
namespace {

// The Win32 VK table only covers digits and OEM punctuation; a letter's
// character comes from the Scheme alphabet (event.ch is 0 for A-Z). Both
// halves of a width path must resolve the unit the same way, or only digits
// get widened -- the 2026-12-02 "only numbers are fullwidth" bug. No platform
// header is involved: the adapters fill event.ch / the Scheme answers
// input_char().
char32_t printable_ascii_unit(const KeyEvent& event, const Scheme& scheme) {
    if (event.ch != 0) return event.ch;
    return scheme.input_char(event.vk);
}

// P2 (owner 2026-12-13): the width switch must work in the CHINESE state too,
// for digits, letters and symbols -- not only in English mode. A Chinese
// session still owns three kinds of key, and widening them would steal them:
//   * pinyin letters belong to the engine: while idle they open a composition,
//     and width is applied where letters are actually committed as text
//     (RawCommit and the English path), so they are excluded here;
//   * a key the scheme maps to Chinese punctuation keeps that glyph -- the
//     punctuation-language switch and the width switch are independent
//     switches, so '.' must stay '。' and must not become '．';
//   * mid-composition digits/space select and '-' '=' ',' '.' page, so the
//     caller only asks this while idle.
// Everything else printable is ours and commits widened (digits 0-9, space,
// and symbols with no Chinese-punctuation form such as '/' '{' '@').
char32_t chinese_idle_fullwidth_unit(const KeyEvent& event,
                                     const Scheme& scheme) {
    const char32_t unit = printable_ascii_unit(event, scheme);
    if (unit < 0x20 || unit > 0x7E) return 0;
    if (scheme.is_input_char(unit)) return 0;
    if (!scheme.punctuation(unit).empty()) return 0;
    return unit;
}

// Composition is UTF-8 (G4 connected conclusion: engines may show CJK in the
// composition window, not just ASCII codes); the host converts it.
void refresh_ui(Host& host, ImeSessionState& state) {
    host.show(state.composition, state.segments, state.pager);
}

void finish_composition(Host& host, ImeSessionState& state) {
    state.engine->cancel();
    state.pager.reset({});
    state.raw_candidates.clear();
    state.composing = false;
    state.composition.clear();
    state.segments.clear();
    host.hide();
}

// Chinese <-> English. Called only from the Shift gesture in wants_key().
//
// Closing must drop an in-flight composition: leaving the letters on screen
// while every following key goes to the application produces a popup that
// never updates (the exact "frozen composition window" symptom).
void set_ime_open(Host& host, ImeSessionState& state, bool open) {
    if (open == host.is_open()) return;
    host.set_open(open);
    // S2 R3: do NOT touch punct_fullwidth here. The Chinese/English language
    // switch and the Chinese/English PUNCTUATION switch are separate controls:
    // an English input session still uses the punctuation form the user chose.
    // (Ownership still passes through wants_key's !is_open() gate, so English
    // keys never produce Chinese punctuation regardless of this flag.)
    if (!open && state.composing) finish_composition(host, state);
}

// Track the last engine output so paging/refresh need no engine call.
void adopt_result(ImeSessionState& state, const Result& result) {
    state.composition = result.composition;
    state.segments = result.segments;
    // Cache the unfiltered list BEFORE the [快] filter runs. A later mode flip
    // rebuilds the pager from this (Engine cannot re-query current candidates).
    state.raw_candidates = result.candidates;
}

// Glyph visibility is a build-time fact on each Candidate, not something to
// probe while typing. [快] (the default) keeps only candidates the bundled
// font can draw; [全] keeps everything. This is the single visibility rule:
//   * if every candidate is invisible the table is misgraded -- keep the
//     list so no syllable becomes untypable (fail-open);
//   * a majority being invisible is normal (27,855 of 44,355 dat entries are
//     tier 1) and must NOT fail open, or [快] would show tofu again;
//   * [全] never calls the filter at all, so the caller's list comes back
//     untouched.
std::vector<Candidate> renderable_candidates(Host& host,
                                             const std::vector<Candidate>& input) {
    if (input.empty()) return input;
    if (host.show_all_glyphs()) return input;

    std::vector<Candidate> kept;
    kept.reserve(input.size());
    for (const auto& candidate : input) {
        if (candidate.glyph_visible) kept.push_back(candidate);
    }

    const std::size_t dropped = input.size() - kept.size();
    if (dropped == 0) return input;
    if (kept.empty()) {
        host.on_candidates_filtered(dropped, input.size(), true);
        return input;
    }
    host.on_candidates_filtered(dropped, input.size(), false);
    return kept;
}

// Emit one picked character and either keep composing or close the session.
//
// The pinyin engine converts left to right, so committing 中 out of
// "zhongguo" leaves "guo" in the composition (Result::composition, candidates
// and segments are all filled in). Dropping that remainder — what an
// unconditional finish_composition() used to do — threw away everything the
// user had typed after the first syllable. A stateless engine returns an empty
// composition here, so this branch is the plain "commit and close" path.
std::u32string apply_commit(Host& host, ImeSessionState& state,
                            const Result& result) {
    if (result.commit_text.empty()) return {};
    const std::u32string text = result.commit_text;

    if (result.composition.empty()) {
        finish_composition(host, state);
    } else {
        adopt_result(state, result);
        state.pager.reset(renderable_candidates(host, result.candidates));
        state.composing = true;
        refresh_ui(host, state);
    }
    return text;
}

}  // namespace

bool wants_key(ImeSessionState& session, const KeyEvent& event, Host& host) {
    // Shift owns Chinese/English. ReactOS gives us every key message, including
    // VK_SHIFT (verified in the trace: `processkey vk=0x10 -> 0`), so the IME
    // implements the toggle itself -- imm32 only stores fOpen and no hot key is
    // registered for Shift.
    //
    // Lone-Shift semantics: a latch cleared by any other key means Shift+A is
    // still a capital A rather than "switch to English, then type a". The
    // switch happens on key-UP, which is where a user expects it.
    if (event.kind == KeyKind::Shift) {
        if (!event.key_up) {
            session.shift_latched = true;
        } else {
            const bool lone = session.shift_latched;
            session.shift_latched = false;
            if (lone) set_ime_open(host, session, !host.is_open());
        }
        return false;
    }

    // A key-UP must never be claimed. This is the only place the decision can
    // be made: ReactOS routes every key message through IntImmProcessKey
    // (co_IntProcessKeyboardMessage sets bKeyUpDown for WM_KEYUP as well) and
    // imm32!ImmProcessKey ignores the transition bit. Claiming a key-up sets
    // pIC->bNeedsTrans, and the following ImmGenerateMessage calls
    // ImeToAsciiEx — which receives no lParam, so it cannot filter either.
    //
    // Symptom when it is wrong: every keystroke reaches the engine twice.
    // "n" becomes "nn", "a" becomes "aa". Doubled letters that still form a
    // legal pinyin prefix are kept (extra characters); the rest are rejected
    // by can_extend() and vanish (missing characters). Both halves of the
    // "extra / lost characters" report come from this one line.
    if (event.key_up) return false;

    session.shift_latched = false;  // Shift was a modifier

    // Ctrl+Alt+G flips the session's [快]/[全] mode. It is handled before
    // the is_open()/modifier gates: switching modes is meaningful in English
    // mode too, and the modifier itself must never be mistaken for input.
    // Key-up is already rejected above, so one press toggles exactly once.
    if (event.kind == KeyKind::ModeToggle) {
        host.toggle_glyph_mode();
        return true;  // claim it: the application must not also see Ctrl+Alt+G
    }

    // M5 (DEF-034, P4: was Ctrl+Shift+S): Ctrl+Alt+S flips the whole-sentence
    // switch. Same double-path
    // handling as ModeToggle: claimed before the is_open/modifier gates, and
    // the engine is told the new value so live sessions take effect at once.
    if (event.kind == KeyKind::SentenceToggle) {
        session.sentence_enabled = !session.sentence_enabled;
        if (session.engine != nullptr) {
            session.engine->set_sentence_enabled(session.sentence_enabled);
        }
        host.toggle_sentence_mode();
        return true;
    }

    // M6/P2 (owner 2026-11-30) + S2 R3 (owner 2026-12-01; DEF-034, P4: was
    // Ctrl+Shift+Space): Ctrl+Alt+Space is
    // the CHARACTER WIDTH switch. It is claimed so Space never reaches the app
    // as a selection, and it flips ONLY session.fullwidth -- not Chinese/English
    // (lone Shift owns that) and not the punctuation-language gate. handle_key's
    // LanguageToggle branch only consumes the IMM32 double path.
    if (event.kind == KeyKind::LanguageToggle) {
        // 2026-12-02: width is per-session. A fresh session (or a session
        // switch) always starts halfwidth; only this explicit toggle flips it.
        session.fullwidth = !session.fullwidth;
        return true;
    }

    // R15 / 2026-12-02: in English mode a printable ASCII key would otherwise
    // bypass the IME and reach the app halfwidth no matter what the toolbar
    // says. ALL printable ASCII units are widened here -- letters, digits and
    // punctuation. Letters are NOT in event.ch (the VK table covers digits and
    // OEM punctuation only); pinyin letters come from Scheme::input_char().
    // Reading only event.ch was why "only digits became fullwidth".
    // One scheme query for the whole function: the width check and the
    // Chinese-mode policy share it, so no extra scheme-policy seam is added.
    const Scheme& scheme = scheme_instance();
    if (!host.is_open() && session.fullwidth && !event.ctrl && !event.alt) {
        const char32_t cp = printable_ascii_unit(event, scheme);
        if (cp >= 0x20 && cp <= 0x7E) return true;
    }

    // Closed = English: every key belongs to the application. This is the whole
    // point of the Shift toggle; without it "switching to English" would leave
    // the IME swallowing letters and inserting Chinese.
    if (!host.is_open()) return false;
    if (event.ctrl || event.alt) return false;

    const char32_t input = scheme.input_char(event.vk);
    if (input != 0 && scheme.is_input_char(input)) return true;

    if (event.kind == KeyKind::Backspace || event.kind == KeyKind::Escape) {
        return session.composing;
    }
    // S2: Enter is only ours mid-composition in Chinese mode. With an empty
    // composition (or in English mode) it must reach the application as a
    // newline — the same pass-through rule as selection/backspace keys.
    if (event.kind == KeyKind::Enter) {
        return session.composing;
    }
    // P2 (owner 2026-12-13): the same width switch in the Chinese state, while
    // idle. Digits, space and symbols without a Chinese-punctuation glyph are
    // claimed here so they commit their fullwidth forms instead of reaching
    // the application halfwidth (the reported "switched to fullwidth and
    // nothing came out fullwidth" symptom). Mid-composition this branch is
    // skipped by design: 1-9 and space select, and - = , . page.
    if (session.fullwidth && !session.composing) {
        if (chinese_idle_fullwidth_unit(event, scheme) != 0) return true;
    }
    if (event.ch == 0) return false;
    // Selection and paging keys (policy owned by the Scheme, G4) are only
    // meaningful mid-composition with candidates on screen; otherwise they
    // pass through to the application (e.g. space in an empty editor).
    if (scheme.is_selection_key(event.ch) || scheme.page_key(event.ch) != 0) {
        // M3: an idle Chinese comma/period is punctuation, not a page key. The
        // page policy above returns false when idle; claim it here so it reaches
        // handle_key. Mid-composition it stays a page key (the branch above won).
        if (!session.composing && session.punct_fullwidth &&
            !scheme.punctuation(event.ch).empty()) {
            return true;
        }
        return session.composing && !session.pager.empty();
    }
    // A punctuation key that is NOT a page key (e.g. '?', '(', '/') still needs
    // claiming when idle -- there is no page branch to fall through.
    if (!session.composing && session.punct_fullwidth &&
        event.ch != 0 && !scheme.punctuation(event.ch).empty()) {
        return true;
    }
    return false;
}

// S2 R3: only the RawCommit (Enter -> typed letters verbatim) path applies the
// character-width policy. Punctuation and candidate commits are deliberately
// EXCLUDED: punctuation glyphs belong to the independent Chinese/English
// punctuation switch (widening an English "," would cancel that choice), and
// candidates are engine text (usually CJK) whose glyphs must not be rewritten.
KeyResult handle_key(ImeSessionState& session, const KeyEvent& event, Host& host) {
    if (session.engine == nullptr) return {};
    // Same single scheme query as wants_key(): the width path and route_key()
    // share it, keeping the scheme-policy seam count unchanged.
    const Scheme& scheme = scheme_instance();

    // IMM32 double path (Win32): ImeProcessKey first asks wants_key(), which
    // claims Ctrl+Alt+G, flips [快]/[全] and refreshes the toolbar. IMM32
    // then calls ImeToAsciiEx with the SAME key -> this function. route_key()
    // has no ModeToggle notion and would treat 'G' as a pinyin letter, turning
    // "zhong" into "zhongg" and replacing the candidate list with a bogus one.
    // Consume it here instead: rebuild the pager under the already-flipped
    // mode and push it to the UI so pages/count update in the same keystroke.
    if (event.kind == KeyKind::ModeToggle) {
        session.pager.reset(
            renderable_candidates(host, session.raw_candidates));
        refresh_ui(host, session);
        return {};
    }

    // M5 double path: ImeProcessKey claimed Ctrl+Alt+S in wants_key(), which
    // already flipped the engine and the scheme's persisted config. IMM32
    // then calls ImeToAsciiEx with the SAME key (no lParam); consume it here
    // so 's' never reaches the pinyin engine as a typed letter.
    if (event.kind == KeyKind::SentenceToggle) {
        return {};
    }

    // M3 double path: ImeProcessKey claimed Ctrl+Alt+Space via wants_key()
    // (reserved hotkey, no state change); IMM32 then calls ImeToAsciiEx with
    // the SAME key. Space is a selection key, so without consuming it here a
    // pending composition would pick a candidate. Consume it: the first path
    // already made the only decision there is to make.
    if (event.kind == KeyKind::LanguageToggle) {
        return {};
    }

    // R15 / 2026-12-02: the IMM32 double path for the English-mode printable
    // above. wants_key() claimed the same resolved unit, so emit it widened.
    // All printable ASCII (letters/digits/punctuation) is covered; Chinese
    // punctuation in Chinese mode still belongs to the separate punctuation
    // table and is never rewritten here.
    if (!host.is_open() && session.fullwidth && !event.ctrl && !event.alt) {
        const char32_t cp = printable_ascii_unit(event, scheme);
        if (cp >= 0x20 && cp <= 0x7E) {
            return {apply_character_width(std::u32string(1, cp), true)};
        }
    }

    // P2 (owner 2026-12-13): the IMM32 double path for the Chinese-state idle
    // widening claimed in wants_key(). Same predicate, so a claimed key always
    // emits exactly one fullwidth code point and a selection key never turns
    // into a widened digit half way through.
    if (host.is_open() && session.fullwidth && !session.composing) {
        const char32_t unit = chinese_idle_fullwidth_unit(event, scheme);
        if (unit != 0) {
            return {apply_character_width(std::u32string(1, unit), true)};
        }
    }

    // X2-c: "which key is this" has one owner (route_key, key_route.cpp);
    // "what to do about it" has another (the switch below). Note that this
    // function no longer touches `scheme`: both policy questions it used to
    // ask inline are asked once, in the router, where a test can answer them
    // without an engine or a host.
    const Intent intent =
        route_key(scheme, event, session.composing);

    switch (intent.kind) {
    case IntentKind::Punctuation:
        // M3: idle fullwidth punctuation. It bypasses the engine entirely (no
        // composition, no candidates) and commits the scheme's text.
        //
        // Paired quotes are the one stateful case: the table returns OPEN+CLOSE
        // and per-HIMC parity picks one, then flips. The discriminator MUST be
        // intent.ch (the source key), not text.size()==2 -- '^'->'……' and
        // '_'->'——' are also two code points but must be committed whole and
        // must never disturb quote parity.
        // G4: the adapter turns every UTF-16 unit into its own WM_IME_CHAR.
        if (intent.ch == U'"') {
            const char32_t glyph = session.dquote_open ? intent.text[0]
                                                       : intent.text[1];
            session.dquote_open = !session.dquote_open;
            return {std::u32string(1, glyph)};
        }
        if (intent.ch == U'\'') {
            const char32_t glyph = session.squote_open ? intent.text[0]
                                                       : intent.text[1];
            session.squote_open = !session.squote_open;
            return {std::u32string(1, glyph)};
        }
        return {intent.text};
    case IntentKind::Select: {
        // The pager resolves selection page-relative, so page 2 digit 1 picks
        // candidate 10 and space picks the first candidate of the page.
        const Candidate* chosen = session.pager.select(intent.slot);
        if (chosen == nullptr || chosen->text.empty()) return {};
        // The pager holds a *filtered* copy of the candidate list ([快] drops
        // tier-1 characters), so its index means nothing to the engine -- hand
        // the text back instead and let the engine decide what is left to
        // convert.
        return {apply_commit(host, session,
                             session.engine->commit_text(chosen->text))};
    }

    case IntentKind::PagePrev:
    case IntentKind::PageNext: {
        const bool moved = intent.kind == IntentKind::PagePrev
                               ? session.pager.prev_page()
                               : session.pager.next_page();
        if (moved) refresh_ui(host, session);
        return {};
    }

    case IntentKind::Backspace: {
        const Result result = session.engine->backspace();
        adopt_result(session, result);
        session.pager.reset(renderable_candidates(host, result.candidates));
        session.composing = !result.composition.empty();
        if (session.composing) refresh_ui(host, session);
        else host.hide();
        return {};
    }

    case IntentKind::Escape:
        finish_composition(host, session);
        return {};

    case IntentKind::RawCommit: {
        // IMM32 double path: ImeProcessKey claims Enter in wants_key(); IMM32
        // then calls ImeToAsciiEx with the SAME key. Only that second path
        // performs the commit, exactly like ModeToggle/LanguageToggle — never
        // commit from wants_key() itself, or the letters would be emitted
        // twice. apply_commit sees an empty remainder and closes the session.
        const Result result = session.engine->commit_raw();
        // S2 R3: this is the ONE path that emits the user's literal ASCII
        // letters, so it is the one place character width applies. Fullwidth
        // turns "ni hao" into "ｎｉ　ｈａｏ"; halfwidth leaves it verbatim.
        std::u32string text = apply_commit(host, session, result);
        text = apply_character_width(text, session.fullwidth);
        return {text};
    }

    case IntentKind::Input: {
        const Result result = session.engine->feed(intent.ch);
        // One line per fed character. The composition string after each feed is
        // the fastest way to separate "the key arrived twice" (letters doubled:
        // `nn`, `aa`) from "the key arrived once and was rejected by
        // can_extend" (composition unchanged). Without it both look like a
        // wrong result. The host adds the window counters it owns.
        host.on_feed(intent.ch, result);
        switch (result.action) {
        case Action::Commit:
            return {apply_commit(host, session, result)};
        case Action::Absorb:
            adopt_result(session, result);
            // X2-w3: typing while page 2 is on screen must not snap back to
            // page 1. Commit / Backspace / Escape still use reset() because
            // those are deliberate boundary events.
            session.pager.replace(
                renderable_candidates(host, result.candidates));
            session.composing = !result.composition.empty();
            refresh_ui(host, session);
            break;
        case Action::Passthrough:
        default:
            break;
        }
        return {};
    }

    case IntentKind::None:
        break;
    }
    return {};
}

}  // namespace imfw
