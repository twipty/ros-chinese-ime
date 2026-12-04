// RosPinyin - Simplified Chinese pinyin IME for ReactOS
// SPDX-License-Identifier: MIT
//
// M6 S2: the unified Settings value object and its persistence seam. This is
// the foundation of the settings dialog — one aggregate value read/written in
// a single atomic blob, with defaults that preserve today's behaviour. It is
// Windows-free (imfw-engine + rospinyin-engine) so every rule is host-tested.

#include <imfw/settings.hpp>
#include <imfw/session_state.hpp>
#include <rospinyin/settings_store.hpp>
#include <rospinyin/scheme.hpp>
#include <imfw/scheme.hpp>

#include <cstdio>
#include <memory>
#include <string>

namespace {

int failures = 0;

void check(bool condition, const char* what) {
    if (!condition) {
        std::fprintf(stderr, "settings test failed: %s\n", what);
        ++failures;
    }
}

}  // namespace

int main() {
    using imfw::Settings;

    // ---- defaults preserve today's behaviour (S1 sub-decision) ------------
    Settings d;
    check(d.candidate_count == 9, "default candidate count is 9");
    check(d.page_keys == imfw::PageKeys::DashEqualCommaPeriod,
          "default page keys are -/= and ,/.");
    check(d.sentence_enabled == true, "default whole-sentence is ON");
    check(d.fullwidth == false, "brand default is halfwidth (crescent icon)");
    check(d.force_english_punctuation == false,
          "default punctuation follows Chinese/English state");
    check(d.candidate_layout == imfw::CandidateLayout::Horizontal,
          "default candidate layout is horizontal");
    check(d.ui_font_size == 12, "default UI font size is 12");

    // ---- serialize/deserialize round-trip --------------------------------
    Settings s;
    s.candidate_count = 5;
    s.page_keys = imfw::PageKeys::CommaPeriod;
    s.sentence_enabled = false;
    s.fullwidth = true;  // flip away from the halfwidth default
    s.force_english_punctuation = true;
    s.candidate_layout = imfw::CandidateLayout::Vertical;
    s.ui_font_size = 16;
    s.candidate_color = 0x00B80259;  // rose-im project magenta
    const std::string blob = s.serialize();
    check(!blob.empty(), "serialize produces a non-empty blob");

    const Settings r = Settings::deserialize(blob);
    check(r.candidate_count == 5, "round-trip: candidate count");
    check(r.page_keys == imfw::PageKeys::CommaPeriod, "round-trip: page keys");
    check(r.sentence_enabled == false, "round-trip: sentence switch");
    check(r.fullwidth == true, "round-trip: fullwidth");
    check(r.force_english_punctuation == true, "round-trip: forced punctuation");
    check(r.candidate_layout == imfw::CandidateLayout::Vertical,
          "round-trip: candidate layout");
    check(r.ui_font_size == 16, "round-trip: UI font size");
    check(r.candidate_color == 0x00B80259, "round-trip: candidate colour");

    // ---- corrupt / missing data falls back to defaults, never crashes -----
    const Settings empty = Settings::deserialize("");
    check(empty.candidate_count == 9 && empty.sentence_enabled,
          "empty blob yields defaults");

    const Settings junk = Settings::deserialize("not-a-settings-file\x00\xff");
    check(junk.candidate_count == 9 && junk.ui_font_size == 12,
          "corrupt blob yields defaults");

    // Out-of-range values are rejected field-by-field (partial corruption).
    const Settings partial = Settings::deserialize(
        "candidate_count=7\nui_font_size=999\nfullwidth=1\n");
    check(partial.candidate_count == 9,
          "invalid candidate count falls back to default");
    check(partial.ui_font_size == 12,
          "invalid font size falls back to default");
    check(partial.fullwidth == true,
          "valid field in a partly-bad blob is still honoured");

    // ---- persistence seam round-trip (in-memory on the host) -------------
    rospinyin::clear_settings_for_test();
    check(rospinyin::load_settings().candidate_count == 9,
          "no persisted settings => defaults");
    Settings p;
    p.candidate_count = 3;
    p.sentence_enabled = false;
    check(rospinyin::save_settings(p), "save_settings succeeds on host");
    const Settings loaded = rospinyin::load_settings();
    check(loaded.candidate_count == 3, "persisted candidate count survives load");
    check(loaded.sentence_enabled == false, "persisted sentence switch survives");
    rospinyin::clear_settings_for_test();

    // Oversized blob is rejected before allocation.
    check(!rospinyin::save_settings_blob(std::string(5 * 1024 * 1024, 'x')),
          "oversized settings blob is rejected");

    // ---- configure() chain is OPEN, not the old declining FALSE ------------
    // S1 finding: PinyinScheme never overrode configure(), so ImeConfigure
    // always returned FALSE and reload_sessions() never ran. Now configure()
    // must accept (return true) and re-read the store so a change takes effect.
    rospinyin::clear_settings_for_test();
    Settings cfg;
    cfg.candidate_count = 5;
    cfg.sentence_enabled = false;
    cfg.fullwidth = false;
    rospinyin::save_settings(cfg);

    rospinyin::PinyinScheme scheme;
    check(scheme.settings().candidate_count == 5,
          "scheme loads persisted settings at construction");
    check(scheme.settings().sentence_enabled == false,
          "scheme loads persisted sentence switch");

    // Change the store behind the scheme, then configure() must re-read it.
    Settings changed = cfg;
    changed.candidate_count = 3;
    changed.sentence_enabled = true;
    changed.fullwidth = true;
    rospinyin::save_settings(changed);
    check(scheme.configure(nullptr), "configure() accepts (returns true)");
    check(scheme.settings().candidate_count == 3,
          "configure() re-reads settings from the store");
    check(scheme.settings().sentence_enabled == true,
          "configure() refreshes the sentence switch");

    // New engines must be built with the current settings (AC2/AC3).
    auto engine = scheme.create_engine();
    check(engine != nullptr, "create_engine returns an engine");

    // reload_data() also refreshes settings (the ImeConfigure success path
    // calls reload_sessions -> reload_data before rebuilding sessions).
    Settings reloaded = changed;
    reloaded.candidate_count = 9;
    rospinyin::save_settings(reloaded);
    scheme.reload_data();
    check(scheme.settings().candidate_count == 9,
          "reload_data() re-reads settings too");

    // M6: the page-key scheme filters which pair actually pages. The default
    // accepts all four keys; CommaPeriod drops -/=; DashEqual drops ,/. This
    // is the scheme's policy hook, so both route_key and wants_key see it.
    check(scheme.settings().page_keys == imfw::PageKeys::DashEqualCommaPeriod,
          "default page keys accept all four");
    check(scheme.page_key(U'-') == -1 && scheme.page_key(U'=') == 1 &&
              scheme.page_key(U',') == -1 && scheme.page_key(U'.') == 1,
          "default scheme: all four keys page");
    reloaded.page_keys = imfw::PageKeys::CommaPeriod;
    rospinyin::save_settings(reloaded);
    scheme.configure(nullptr);
    check(scheme.page_key(U'-') == 0 && scheme.page_key(U'=') == 0 &&
              scheme.page_key(U',') == -1 && scheme.page_key(U'.') == 1,
          "CommaPeriod scheme: only ,/. page");
    reloaded.page_keys = imfw::PageKeys::DashEqual;
    rospinyin::save_settings(reloaded);
    scheme.configure(nullptr);
    check(scheme.page_key(U'-') == -1 && scheme.page_key(U'=') == 1 &&
              scheme.page_key(U',') == 0 && scheme.page_key(U'.') == 0,
          "DashEqual scheme: only -/= page");

    // M6: force-English-punctuation makes the scheme decline the fullwidth
    // table entirely. Both the router (route_key) and the ownership gate
    // (wants_key) ask punctuation(), so one hook keeps them consistent: an
    // empty result means the key reaches the application as halfwidth ASCII.
    check(!scheme.punctuation(U',').empty(),
          "default: Chinese punctuation is available");
    reloaded.force_english_punctuation = true;
    rospinyin::save_settings(reloaded);
    scheme.configure(nullptr);
    check(scheme.punctuation(U',').empty() && scheme.punctuation(U'^').empty(),
          "forced English punctuation: scheme declines the fullwidth table");

    // R15: the width button/hotkey writes through the same persisted blob.
    // Toggle twice and verify both the in-memory scheme and the store follow,
    // while the punctuation choice stays untouched.
    reloaded.fullwidth = false;
    reloaded.force_english_punctuation = false;
    rospinyin::save_settings(reloaded);
    scheme.configure(nullptr);
    check(!scheme.settings().fullwidth, "R15: startup width is halfwidth");
    check(scheme.toggle_character_width(), "R15: toggle flips to fullwidth");
    check(scheme.settings().fullwidth &&
              rospinyin::load_settings().fullwidth,
          "R15: fullwidth is persisted");
    check(!scheme.toggle_character_width(), "R15: toggle returns to halfwidth");
    check(!rospinyin::load_settings().fullwidth &&
              !rospinyin::load_settings().force_english_punctuation,
          "R15: width toggle leaves the punctuation choice alone");

    // ---- settings are injected into each new session ---------------------
    // The Win32 session store calls apply_settings_to_session() when it builds
    // a session; the logic is platform-free and pinned here. A session must
    // pick up candidate count, full/halfwidth and the sentence switch from the
    // scheme snapshot, so a dialog edit reaches the very next keystroke (AC3).
    reloaded.candidate_count = 5;
    reloaded.fullwidth = false;
    reloaded.sentence_enabled = false;
    reloaded.force_english_punctuation = false;
    rospinyin::save_settings(reloaded);
    scheme.configure(nullptr);
    imfw::ImeSessionState session;
    imfw::apply_settings_to_session(session, scheme.settings());
    check(session.pager.page_size_limit() == 5,
          "session pager takes the configured candidate count");
    // S2 R3: width and punctuation are independent. halfwidth (false) comes
    // from Settings::fullwidth; Chinese punctuation (true) comes from the
    // SEPARATE force_english_punctuation=false. The old check asserted
    // !punct_fullwidth here because the two were wrongly coupled.
    check(!session.fullwidth,
          "session starts in halfwidth from Settings");
    check(session.punct_fullwidth,
          "punctuation gate follows force_english_punctuation, not width");
    check(!session.sentence_enabled,
          "session sentence switch comes from Settings, not hardcoded true");

    // Defaults produce the 2026-12-01 brand state (candidate 9, halfwidth).
    imfw::ImeSessionState fresh;
    imfw::apply_settings_to_session(fresh, imfw::Settings{});
    check(fresh.pager.page_size_limit() == 9 && !fresh.fullwidth &&
              fresh.sentence_enabled,
          "default Settings rebuild the brand-default session state");

    rospinyin::clear_settings_for_test();

    if (failures != 0) {
        std::fprintf(stderr, "%d settings test(s) failed\n", failures);
        return 1;
    }
    std::printf("RosPinyin settings OK (defaults, round-trip, fallback, seam)\n");
    return 0;
}
