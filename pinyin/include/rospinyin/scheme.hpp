// RosPinyin - Simplified Chinese pinyin IME for ReactOS
// SPDX-License-Identifier: MIT
//
// PinyinScheme: the RosPinyin implementation of the reusable framework's
// plugin contract (imfw/scheme.hpp). Everything pinyin-specific lives here
// or in the session/normalization code — the framework itself stays free of
// pinyin knowledge so a shape-based IME can reuse it unchanged.

// status: candidate — pinyin scheme declaration against imfw::Scheme

#pragma once

#include <imfw/code_table.hpp>
#include <imfw/scheme.hpp>
#include <rospinyin/umode_index.hpp>
#include <rospinyin/user_lexicon.hpp>

#include <cstdint>
#include <memory>

namespace rospinyin {

class PinyinScheme final : public imfw::Scheme {
public:
    PinyinScheme();

    // ---- identity and resources ----
    const wchar_t* ui_server_class() const override;
    const wchar_t* composition_class() const override;
    const wchar_t* candidate_class() const override;
    const wchar_t* toolbar_class() const override;
    // Non-IMM32 UI identity. Kept at their historic spellings so pipa's
    // window classes and settings caption do not change with this refactor.
    const wchar_t* soft_keyboard_class() const override;
    const wchar_t* settings_dialog_class() const override;
    const wchar_t* settings_title() const override;
    const wchar_t* const* deferred_settings_items(
        std::size_t* count) const override;
    const char* settings_file_stem() const override;
    const wchar_t* toolbar_label() const override;
    // "开" / "关": the toolbar's Chinese/English indicator. The shell tray's
    // red 中 belongs to the keyboard layout and must not move on Shift; this
    // string is the state, and it is the only thing that does move.
    const wchar_t* toolbar_state_label(bool open) const override;

    // ---- key policy ----
    char32_t input_char(std::uint32_t vk) const override;
    bool is_input_char(char32_t cp) const override;
    // M3: Chinese punctuation is a language fact shared by every Chinese
    // scheme -> forward to the ONE framework table, never build a private one.
    std::u32string punctuation(char32_t ch) const override;
    // M6: which key pair pages is a user setting. Both the router and the
    // ownership gate ask this one hook, so filtering here keeps them in sync.
    int page_key(char32_t ch) const override;

    // ---- engine ----
    std::unique_ptr<imfw::Engine> create_engine() const override;

    // ---- data ----
    // Data is scheme-owned: the system-directory .dat when present, the
    // built-in fallback table otherwise (see dat_source.hpp). The framework
    // never sees the table. reload_data() may run on a const scheme from a
    // foreign thread while engines still hold the previous generation; the
    // swap is a single pointer write under the framework's session lock.
    void reload_data() const override;

    // M5: whole-sentence switch, independent of [快]/[全]. Toggling persists
    // to the config file and updates new engines; live sessions pick the new
    // value up through Engine::set_sentence_enabled on the toggle keystroke.
    bool sentence_enabled() const override;
    void toggle_sentence_mode() const override;

    // ---- M6 settings ------------------------------------------------------
    // The single settings snapshot. configure()/reload_data() re-read it from
    // the store; new engines and sessions are built from it, so a settings
    // change takes effect after reload_sessions() without re-login (AC3).
    imfw::Settings settings() const override;
    bool configure(void* parent) const override;
    // R11: dedicated toolbar/com-menu punctuation-language toggle. Persists
    // the whole Settings blob (a failed write never blocks typing) and
    // returns the new force_english_punctuation value.
    bool toggle_punctuation_mode() const override;
    // R15: flip and persist `Settings::fullwidth`, returning the new value.
    bool toggle_character_width() const override;
    // R12: RosePinyin brand accent #B80259. The framework default is neutral
    // (0); the colour belongs to the scheme that owns the brand.
    std::uint32_t accent_rgb() const noexcept override;

private:
    // Mutable: reload_data() is logically const for the framework (the
    // scheme's observable behaviour — what it feeds engines — stays the
    // same kind of table); the pointer swap replaces the generation.
    // Shared so in-flight sessions keep a valid table across reloads.
    mutable std::shared_ptr<const imfw::CodeTable> table_;
    // M5: scheme-owned self-learning lexicon. Engines get a non-owning view
    // (create_engine) so commits from any session accumulate into one word
    // list. Unlike table_, it is NOT replaced by reload_data(): a config tool
    // swapping the dat must not erase what the user has learned (S1 note).
    // Loaded once at construction from the persisted blob (AC5).
    mutable UserLexicon user_lexicon_;
    // M6: the aggregate settings are the ONE source of truth — including the
    // whole-sentence flag (sentence_enabled()/toggle_sentence_mode() now read
    // and write settings_.sentence_enabled). Mutable for the logically-const
    // configure/reload hooks that refresh it from the store.
    mutable imfw::Settings settings_;
};

}  // namespace rospinyin
