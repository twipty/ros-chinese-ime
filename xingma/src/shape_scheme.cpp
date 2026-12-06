// RosXingMa - shape-code IME for ReactOS
// SPDX-License-Identifier: MIT

#include <roxingma/shape_scheme.hpp>

#include <roxingma/shape_session.hpp>
#include <roxingma/settings_store.hpp>

#include <imfw/punctuation.hpp>
#include <imfw/settings_ui.hpp>

#include <cstdint>
#include <memory>
#include <string>
#include <utility>

namespace roxingma {
namespace {

// IMEINFOEX.wszUIClass[16] holds at most 15 characters + NUL. imm32 copies
// the name with StringCchCopyW and then looks up the *truncated* class; an
// overlong name makes the IME silently never load (pinyin's 17-character
// "RosPinyinUIServer" was exactly that bug). Assert all four at compile time.
constexpr wchar_t kUiServerClass[] = L"RosXingMaUI";
constexpr wchar_t kCompositionClass[] = L"RosXingMaComp";
constexpr wchar_t kCandidateClass[] = L"RosXingMaCand";
constexpr wchar_t kToolbarClass[] = L"RosXingMaBar";
// Shared-UI windows also need per-product class names: two IME DLLs in one
// process must never register the same WndProc under the same class.
constexpr wchar_t kSoftKeyboardClass[] = L"RosXingMaSoftKey";
constexpr wchar_t kSettingsDialogClass[] = L"RosXingMaSettingsDlg";
constexpr wchar_t kSettingsTitle[] = L"RosXingMa 设置";
constexpr char kSettingsFileStem[] = "roxingma-settings.dat";

template <std::size_t N>
constexpr bool fits_ime_class(const wchar_t (&)[N]) noexcept {
    return N - 1 <= 15;
}
static_assert(fits_ime_class(kUiServerClass), "UI class must fit wszUIClass[16]");
static_assert(fits_ime_class(kCompositionClass), "composition class too long");
static_assert(fits_ime_class(kCandidateClass), "candidate class too long");
static_assert(fits_ime_class(kToolbarClass), "toolbar class too long");

}  // namespace

// ---- construction -------------------------------------------------------

ShapeScheme::ShapeScheme()
    : owned_store_(std::make_unique<ShapeStore>()), store_(*owned_store_) {}

ShapeScheme::ShapeScheme(ShapeStore& store) noexcept
    : owned_store_(), store_(store) {}

// ---- identity -----------------------------------------------------------

const wchar_t* ShapeScheme::ui_server_class() const { return kUiServerClass; }
const wchar_t* ShapeScheme::composition_class() const {
    return kCompositionClass;
}
const wchar_t* ShapeScheme::candidate_class() const { return kCandidateClass; }
const wchar_t* ShapeScheme::toolbar_class() const { return kToolbarClass; }
const wchar_t* ShapeScheme::toolbar_label() const { return L"形"; }

const wchar_t* ShapeScheme::toolbar_state_label(bool open) const {
    return open ? L"开" : L"关";
}

// ---- shared-UI identity --------------------------------------------------

const wchar_t* ShapeScheme::soft_keyboard_class() const {
    return kSoftKeyboardClass;
}
const wchar_t* ShapeScheme::settings_dialog_class() const {
    return kSettingsDialogClass;
}
const wchar_t* ShapeScheme::settings_title() const { return kSettingsTitle; }

const wchar_t* const* ShapeScheme::deferred_settings_items(
    std::size_t* count) const {
    // No shape-specific deferred features: an empty list suppresses the whole
    // placeholder section instead of showing pinyin's roadmap.
    if (count != nullptr) *count = 0;
    return nullptr;
}

const char* ShapeScheme::settings_file_stem() const {
    return kSettingsFileStem;
}

imfw::Scheme::UiCapabilities ShapeScheme::ui_capabilities() const noexcept {
    return {false, true};  // sentence is pinyin-only; soft keyboard is shared
}

// ---- key policy ---------------------------------------------------------

char32_t ShapeScheme::input_char(std::uint32_t vk) const {
    if (vk >= 'A' && vk <= 'Z') return static_cast<char32_t>(vk - 'A' + 'a');
    if (vk >= 'a' && vk <= 'z') return static_cast<char32_t>(vk);
    return 0;  // shape codes contain letters only; no pinyin apostrophe
}

bool ShapeScheme::is_input_char(char32_t cp) const {
    const auto table = store_.current();
    if (!table || table->empty()) return false;  // no table => pass keys through
    if (cp < 0x21 || cp > 0x7E) return false;
    const std::string& alphabet = table->alphabet();
    return alphabet.find(static_cast<char>(cp)) != std::string::npos;
}

std::u32string ShapeScheme::punctuation(char32_t ch) const {
    // One shared table lives in the framework; copying it here would let the
    // two schemes drift apart.
    return imfw::fullwidth_punctuation(ch);
}

// ---- engine / data ------------------------------------------------------

std::unique_ptr<imfw::Engine> ShapeScheme::create_engine() const {
    // The snapshot keeps the dat bytes alive even if reload_data() swaps the
    // store's table while this session is still composing.
    return std::make_unique<ShapeSession>(store_.current());
}

void ShapeScheme::reload_data() const {
    (void)store_.reload();
    // An external config tool may have replaced the settings file too.
    settings_loaded_ = false;
}

// ---- M6 settings ---------------------------------------------------------

imfw::Settings ShapeScheme::settings() const {
    if (!settings_loaded_) {
        settings_ = load_settings();
        settings_loaded_ = true;
    }
    return settings_;
}

bool ShapeScheme::configure(void* parent) const {
    imfw::Settings edited = settings();
    if (!imfw::edit_settings(parent, &edited)) return false;
    (void)save_settings(edited);
    settings_ = edited;
    settings_loaded_ = true;
    reload_data();
    // True tells the framework to reload sessions from the new snapshot.
    return true;
}

bool ShapeScheme::toggle_punctuation_mode() const {
    imfw::Settings next = settings();
    next.force_english_punctuation = !next.force_english_punctuation;
    (void)save_settings(next);
    settings_ = next;
    return next.force_english_punctuation;
}

std::uint32_t ShapeScheme::accent_rgb() const noexcept { return 0x007C17DF; }

}  // namespace roxingma
