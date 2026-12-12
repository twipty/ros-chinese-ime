// imfw — reusable IMM32 input-method framework for ReactOS
// SPDX-License-Identifier: MIT
// See LICENSE and NOTICE.txt at the repository root.
//
// Per-input-context state, with the Windows part removed.
//
// Why it moved here (X2-a): the struct used to sit next to the IMM32 session
// store, and it is the only reason the key policy could not be compiled
// against the host. Nothing in it is platform-specific — an engine, a pager,
// two strings and three flags — so it belongs to the portable core. What stays
// platform-specific is the store that hands out one instance per HIMC
// (framework/platform/win32/imm32/session_store.hpp), because its key type
// rpimm::InputContext is an IMM32 handle.

// status: candidate — immutable session snapshot, evolves with session

#pragma once

#include <imfw/candidate_pager.hpp>
#include <imfw/engine.hpp>
#include <imfw/settings.hpp>

#include <memory>
#include <string>
#include <vector>

namespace imfw {

struct ImeSessionState {
    std::unique_ptr<Engine> engine;
    CandidatePager pager;
    bool composing = false;  // true while there is an active composition
    std::string composition;             // last engine composition
    std::vector<std::string> segments;   // last engine segmentation
    // The engine's UNFILTERED candidate list from the last result. The pager
    // holds only the [快]-filtered copy, and Engine has no "re-query current
    // candidates" method, so a [快]/[全] flip needs this cache to rebuild the
    // pager immediately (FR-5). Refreshed on every feed/backspace/commit that
    // carries candidates; cleared when the composition ends.
    std::vector<Candidate> raw_candidates;
    // Set on VK_SHIFT down and cleared by any other key, so only a *lone*
    // Shift toggles Chinese/English (Shift+A must stay a capital A).
    bool shift_latched = false;
    // The OS-side fOpen was set once for this session (see AlignOpenStatus).
    // After that the flag belongs to the user: re-aligning would undo an
    // English toggle on the next focus change.
    bool open_initialized = false;
    // [快] (false, default) vs [全] (true). Per-HIMC, reset when the session
    // is released; never persisted to registry, config or any other store.
    bool full_glyph = false;
    // M5: whole-sentence switch. Loaded once from the scheme's persisted
    // config at session creation; independent of full_glyph. Not reset per
    // keystroke -- only the SentenceToggle hotkey flips it.
    bool sentence_enabled = true;
    // M6/P2 + S2 R3 (owner 2026-12-01): full/halfwidth is a CHARACTER WIDTH
    // control. It widens printable ASCII letters/digits/symbols on commit via
    // imfw::apply_character_width(); it is NOT the Chinese/English flag (`open`)
    // and NOT the punctuation-language gate (`punct_fullwidth`). Toggled by
    // Ctrl+Shift+Space / the toolbar Width icon, never by a punctuation edit.
    bool fullwidth = false;  // 2026-12-02: per-session, halfwidth default
    // M3: whether the Scheme emits fullwidth Chinese punctuation forms. The
    // router gates on this flag in wants_key/handle_key, not on fOpen directly.
    // S2 R3 DECOUPLED: this is the Chinese-vs-English PUNCTUATION control,
    // derived from Settings::force_english_punctuation ALONE. It no longer
    // follows `fullwidth` (a character-width choice) nor `open` (a language
    // choice): a width flip cannot change which punctuation glyph appears.
    bool punct_fullwidth = true;
    // M3 v6: Chinese paired-quote alternation. true = the next `"` / `'`
    // commits the OPEN glyph (“ / ‘), false = the CLOSE glyph (” / ’).
    // Each quote has its own parity so nested quotes (“他说'你好'”) work;
    // both are per-HIMC and never persisted. Only the Punctuation commit
    // branch flips them -- English state and mid-composition leave them alone,
    // and multi-code-point keys ('……' / '——') are committed whole instead.
    bool dquote_open = true;
    bool squote_open = true;
};

// M6: apply a settings snapshot to a freshly created session. Platform-free so
// the Win32 session store and the host tests call the SAME logic; a dialog edit
// reaches the next keystroke because reload_sessions() rebuilds every session
// through this function.
//
// S2 R3: the two width-ish fields come from INDEPENDENT sources:
//   * fullwidth       <- always false at session creation (2026-12-02 owner:
//                        "默认和切换会话后都是半角，主动切换后变为全角"). It is
//                        a per-session state, NOT a persisted setting, so an
//                        old config that once saved fullwidth cannot make a
//                        new session start wide.
//   * punct_fullwidth <- !force_english_punctuation        (punctuation language)
// Neither derives from the other, so changing one can never move the other.
inline void apply_settings_to_session(ImeSessionState& session,
                                      const Settings& settings) {
    session.pager.set_page_size(settings.candidate_count);
    session.fullwidth = false;
    session.punct_fullwidth = !settings.force_english_punctuation;
    session.sentence_enabled = settings.sentence_enabled;
    if (session.engine != nullptr) {
        session.engine->set_sentence_enabled(settings.sentence_enabled);
    }
}

}  // namespace imfw
