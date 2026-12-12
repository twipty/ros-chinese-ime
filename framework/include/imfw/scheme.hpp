// imfw — reusable IMM32 input-method framework for ReactOS
// SPDX-License-Identifier: MIT
// See LICENSE and NOTICE.txt at the repository root.
//
// Per-input-method plugin contract. The framework owns everything an IME
// has in common — the IMM32 entry points, key routing, candidate paging,
// composition/candidate/toolbar windows. A concrete input method (pinyin
// today, a shape IME next) supplies this Scheme and owns its own data: the
// framework never loads, holds or passes a code table (dat_filename /
// load_fallback were removed when data ownership moved into the schemes;
// the generic CodeTable utility class stays in imfw for schemes that want
// it).
//
// The interface is deliberately free of Windows headers: `vk` is a plain
// virtual-key number, so pinyin/scheme code builds and is unit-tested on
// Linux exactly like the rest of the engine.
//
// Wiring: scheme_instance() (bottom of this file) is the framework's query
// entry point; the assembling module (e.g. ime/scheme_reg.cpp) supplies
// imfw::scheme_factory(), which the registry calls lazily on first use — never
// from DllMain beyond constructing a trivial static object. See
// imfw/scheme_registry.hpp for the seam and how a test injects a fake.

// status: candidate — scheme policy contract; M3 punctuation and M7 scenes keep extending it

#pragma once

#include <imfw/engine.hpp>
#include <imfw/settings.hpp>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>

namespace imfw {

class Scheme {
public:
    virtual ~Scheme() = default;

    // ---- identity and resources ------------------------------------------

    // Data policy: every scheme owns its data entirely. The framework never
    // loads, holds or passes a code table; the scheme decides where its data
    // lives (system directory .dat, multi-pack store, embedded resource) and
    // hands each engine its own view through create_engine(). A configuration
    // tool signals data changes through reload_data() (see below).
    // No dat_filename / load_fallback on purpose — those were the old
    // framework-managed-table contract (xingma gap G2 sentinel), removed when
    // data ownership moved fully into the schemes.

    // ---- IMM32 window-class names (Win32 assembly only) ------------------
    // These four names are IMM32 *assembly* details, not input-method logic:
    // ImeInquire hands ui_server_class() to imm32, which registers the class
    // and builds composition / candidate / toolbar windows with the others.
    // A non-Win32 frontend (e.g. a Haiku BInputServerMethod add-on) has no
    // window classes at all, so the core contract no longer forces a Scheme to
    // implement them. The default nullptr means "this scheme has no IMM32
    // window classes"; the Win32 assembly asserts non-null before using them
    // (see imm_entry.cpp / ui_server.cpp / ime_ui.cpp), so a Win32 Scheme that
    // forgets to override fails loudly at load instead of passing nullptr to
    // wcsncpy/RegisterClassExW.
    //
    // For a Win32 Scheme, ui_server_class() still has a hard limit of 15 chars:
    // imm32 copies what ImeInquire returns into IMEINFOEX.wszUIClass[16] /
    // IMEDPI.szUIClass[16] with StringCchCopyW and then looks the class up by
    // the *truncated* name; a longer name makes GetClassInfoW fail and imm32
    // rejects the IME with fLoadFlag=1, externally visible only as "the IME
    // never loads" (see PinyinScheme for the static_assert).
    virtual const wchar_t* ui_server_class() const { return nullptr; }
    // Per-IME names let two IME DLLs coexist in one process.
    virtual const wchar_t* composition_class() const { return nullptr; }
    virtual const wchar_t* candidate_class() const { return nullptr; }
    virtual const wchar_t* toolbar_class() const { return nullptr; }

    // ---- non-IMM32 UI window classes (Win32 assembly only) ---------------
    // The soft keyboard and the settings dialog are registered by the shared
    // Win32 UI layer, but their class names must be per-product: two IME DLLs
    // loaded in one process would otherwise fight over the same registered
    // class (and the first registered WndProc would serve both). A frontend
    // without these windows keeps the nullptr default; the Win32 bridge
    // declines to create the window instead of passing nullptr to
    // RegisterClassExW/CreateWindowExW.
    virtual const wchar_t* soft_keyboard_class() const { return nullptr; }
    virtual const wchar_t* settings_dialog_class() const { return nullptr; }
    // Caption of the settings dialog. nullptr lets the UI use a neutral title.
    virtual const wchar_t* settings_title() const { return nullptr; }

    // Deferred ("待排期") rows shown as DISABLED placeholders in the settings
    // dialog. A scheme with no deferred features returns nullptr/0: the UI
    // then omits the whole section instead of showing somebody else's feature
    // list under a neutral caption. The array is borrowed; it must outlive
    // the call (a static table is the intended shape).
    virtual const wchar_t* const* deferred_settings_items(
        std::size_t* count) const {
        if (count != nullptr) *count = 0;
        return nullptr;
    }

    // Product-specific settings blob name, used by the framework's
    // SettingsStore path (Port::system_data_dir() + this stem). Empty keeps a
    // scheme out of the persistence layer entirely.
    virtual const char* settings_file_stem() const { return nullptr; }

    // Per-product toolbar features. Defaults keep pipa behaviour (everything
    // on). A scheme whose engine has no such feature must turn it off here so
    // the Win32 toolbar removes the button instead of showing a fake switch.
    struct UiCapabilities {
        bool sentence = true;
        bool soft_keyboard = true;
    };
    virtual UiCapabilities ui_capabilities() const noexcept { return {}; }

    // Short label shown in the toolbar while this IME is active ("拼"). This
    // names the *input method*, not its state: the state is the next virtual.
    virtual const wchar_t* toolbar_label() const = 0;

    // Toolbar state text for an open/closed IME ("开" / "关"), painted after
    // the label as "拼:开". Empty (the default) means "this scheme has no
    // state to show" and the toolbar keeps the bare label.
    //
    // This split is the fix for a wrong mental model: Shift switches the IME's
    // Chinese/English state, not the keyboard layout. The shell's own tray
    // indicator follows the *layout* (a red 中 that must NOT change when Shift
    // is pressed); the one thing that can show the state is our own toolbar,
    // and it can only do so if the state text comes from the scheme that owns
    // the language.
    virtual const wchar_t* toolbar_state_label(bool open) const {
        (void)open;
        return nullptr;
    }

    // ---- key policy --------------------------------------------------------
    // Framework gap G4: the framework used to hardcode selection and paging
    // keys, so an engine could neither see those keys nor redefine them.
    // The policy now lives here with the classic defaults; a scheme may
    // override either half. The framework still routes backspace and Esc
    // itself and still only consumes selection/page keys mid-composition
    // with candidates on screen (otherwise they reach the application).
    //
    // The scheme additionally owns its input alphabet:
    //   input_char(vk) translates a virtual key to a code point (pinyin:
    //   a-z and the apostrophe; a shape IME: its letter range). Uppercase
    //   is normalized by the scheme.

    // Canonical code point for a virtual key, or 0 when the key is not part
    // of this IME's input alphabet.
    virtual char32_t input_char(std::uint32_t vk) const = 0;

    // True when feed() accepts this code point.
    virtual bool is_input_char(char32_t cp) const = 0;

    // Keys that pick a candidate from the pager: space selects the first,
    // digits '1'..'9' select by page-relative index. Default matches the
    // classic behaviour.
    virtual bool is_selection_key(char32_t ch) const {
        return ch == U' ' || (ch >= U'1' && ch <= U'9');
    }

    // Paging direction for a key: +1 next page, -1 previous page, 0 when
    // the key does not page. Default: '-' and ',' previous; '=' and '.'
    // next.
    virtual int page_key(char32_t ch) const {
        if (ch == U'-' || ch == U',') return -1;
        if (ch == U'=' || ch == U'.') return 1;
        return 0;
    }

    // M3: the fullwidth Chinese punctuation this scheme wants for `ch`, or an
    // empty string when the key has no Chinese form / this scheme does not do
    // Chinese punctuation. A Chinese scheme forwards to
    // imfw::fullwidth_punctuation() (the ONE shared table); the default empty
    // keeps English/toy schemes and the pre-M3 behaviour untouched. The router
    // only asks this when idle (no composition), so a key that is also a page
    // key (`,` `.`) still pages mid-composition.
    // The string (not char32_t) is required by multi-code-point forms such as
    // '^' -> '……'; an empty result is the exact analogue of the old `== 0`.
    virtual std::u32string punctuation(char32_t ch) const {
        (void)ch;
        return {};
    }

    // ---- engine ----------------------------------------------------------

    // One engine instance per input context. The scheme builds it against
    // its own data (a pinyin CodeTable, a shape ShapeStore, ...); the
    // framework never touches that data.
    virtual std::unique_ptr<Engine> create_engine() const = 0;

    // ---- configuration and data reload --------------------------------------
    // Framework gap G3: ImeConfigure used to always decline (FALSE), forcing
    // users into the start menu / command line. When the scheme can show its
    // own configuration UI (in-process dialog or launching an external tool),
    // implement this hook: `parent` is the caller's window handle (opaque
    // here so the interface stays free of Windows headers). Return true when
    // the request was handled — the framework then reloads sessions, which
    // calls reload_data() first (below), and reports success to IMM32. The
    // default keeps declining.
    virtual bool configure(void* parent) const {
        (void)parent;
        return false;
    }

    // Called by the framework before sessions are rebuilt (ImeConfigure
    // success path and reload_sessions). Re-read data files, swap packs or
    // re-derive whatever the scheme's engines need; create_engine() picks
    // the new state up. The default is a no-op for schemes whose data cannot
    // change at runtime.
    virtual void reload_data() const {}

    // M5: whole-sentence switch. Default ON/no-op keeps schemes without
    // sentence support unaffected. PinyinScheme overrides to persist the
    // flag in its independent config file (not the registry, not [快]/[全]).
    virtual bool sentence_enabled() const { return true; }
    virtual void toggle_sentence_mode() const {}

    // M6: the aggregate settings snapshot this scheme is currently running
    // with. The framework's session creation and the settings dialog read
    // this; a scheme without M6 support returns defaults, so toy/shape schemes
    // need no change. configure()/reload_data() are expected to refresh it.
    virtual Settings settings() const { return Settings{}; }

    // R11: flip the Chinese/English punctuation language and return the NEW
    // `force_english_punctuation` value. Independent of character width: a
    // scheme that does not persist settings keeps the default (false) and
    // needs no override. The toolbar button is the primary entry point.
    virtual bool toggle_punctuation_mode() const { return false; }

    // R15: character width is another toolbar-owned toggle. A scheme that
    // persists Settings flips and returns the NEW `fullwidth` value; the
    // framework default is a no-op so toy/shape schemes keep their behaviour.
    virtual bool toggle_character_width() const { return settings().fullwidth; }

    // R12 / 2026-12-02 layering: the accent is a per-Scheme BRAND property,
    // not a framework default and not a Win32 painter literal. 0x00RRGGBB;
    // 0 means "no brand specified" (a UI backend falls back to its neutral
    // colour). RosePinyin/RoseXingma override with #B80259 / #7C17DF. Keeping
    // the core neutral stops one product's brand colour from leaking into a
    // second Scheme or a second frontend.
    virtual std::uint32_t accent_rgb() const noexcept { return 0; }
};

// The scheme this binary was assembled with, or the one a test installed
// (imfw::SchemeRegistry::install). Defined by the framework over the assembly's
// scheme_factory(), so swapping or faking a scheme no longer means touching
// this layer or redefining this symbol.
Scheme& scheme_instance();

}  // namespace imfw
