// RosXingMa - shape-code IME for ReactOS
// SPDX-License-Identifier: MIT

#include <roxingma/shape_scheme.hpp>

#include <roxingma/shape_session.hpp>

#include <imfw/punctuation.hpp>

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

void ShapeScheme::reload_data() const { (void)store_.reload(); }

bool ShapeScheme::configure(void* parent) const {
    (void)parent;
    return false;  // framework default until the P4 config tool is assembled
}

}  // namespace roxingma
