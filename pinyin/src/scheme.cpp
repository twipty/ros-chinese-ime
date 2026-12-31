// RosPinyin - Simplified Chinese pinyin IME for ReactOS
// SPDX-License-Identifier: MIT
//
// PinyinScheme: RosPinyin's implementation of imfw::Scheme. Windows-free so
// it builds and is unit-tested on Linux together with the session code.
// The built-in fallback table moved here from the old ime/dat_loader.cpp —
// it is pinyin data and therefore belongs to the plugin, not the framework.
//
// ROSPINYIN_BUILTIN_TABLE (decision 2026-11-19): the 109-reading embedded
// table is test/diagnostic infrastructure, not a release safety net — the
// supported install path already guarantees the .dat. Release builds
// compile with the switch OFF, so the symbols below stay out of the binary;
// load_builtin_table() still exists (emptying the table) so host tests that
// reference it compile in both configurations. What a release build does
// when the .dat is missing is pinned by tests/builtin_gate_test.cpp: the
// empty-table contract — letters accumulate, candidates stay empty,
// Backspace/Esc are the exits, nothing crashes.

#include <rospinyin/scheme.hpp>
#include <rospinyin/dat_source.hpp>
#include <rospinyin/settings_store.hpp>
#include <rospinyin/pinyin.hpp>
#include <rospinyin/pinyin_session.hpp>
#include <imfw/punctuation.hpp>
#include <imfw/settings_ui.hpp>

#include <cstdint>
#include <memory>
#include <string>
#include <utility>

namespace rospinyin {
namespace {

#if defined(ROSPINYIN_BUILTIN_TABLE)
// Canonical readings use the digit tone immediately after the vowel and 'v'
// for the u-umlaut (see docs/milestones/m2/M2-DATA-PLAN.md section 7).
struct BuiltinReading {
    const char* reading;
    const wchar_t* chars;  // BMP Hanzi: wchar_t value == code point
};

constexpr BuiltinReading kBuiltin[] = {
    {"de",    L"的得地"},
    {"yi1",   L"一衣医依"},
    {"yi4",   L"意义易亿"},
    {"shi4",  L"是事时世市试"},
    {"shi1",  L"师诗失"},
    {"shi2",  L"十实石时"},
    {"bu4",   L"不步部"},
    {"le",    L"了乐"},
    {"zai4",  L"在再"},
    {"ren2",  L"人仁"},
    {"you3",  L"有友"},
    {"you4",  L"又右幼"},
    {"wo3",   L"我"},
    {"ta1",   L"他她它"},
    {"na4",   L"那"},
    {"na3",   L"哪"},
    {"zhe4",  L"这著"},
    {"zhong1",L"中终钟"},
    {"zhong4",L"重种"},
    {"guo2",  L"国"},
    {"guo4",  L"过"},
    {"ni3",   L"你"},
    {"ni2",   L"尼泥"},
    {"hao3",  L"好"},
    {"hao4",  L"号"},
    {"pin1",  L"拼"},
    {"yin1",  L"音因"},
    {"nv3",   L"女"},
    {"lv4",   L"律绿"},
    {"lv3",   L"旅吕"},
    {"lve4",  L"略"},
    {"nve4",  L"虐"},
    {"kou3",  L"口"},
    {"shou3", L"手首"},
    {"xin1",  L"心新"},
    {"mu4",   L"目木"},
    {"ri4",   L"日"},
    {"yue4",  L"月越"},
    {"shui3", L"水"},
    {"huo3",  L"火"},
    {"shan1", L"山"},
    {"tian1", L"天添"},
    {"da4",   L"大"},
    {"xiao3", L"小晓"},
    {"duo1",  L"多"},
    {"shao3", L"少"},
    {"shang4",L"上"},
    {"xia4",  L"下夏"},
    {"zuo3",  L"左"},
    {"qian2", L"前钱"},
    {"hou4",  L"后厚"},
    {"dong1", L"东冬"},
    {"xi1",   L"西吸希"},
    {"nan2",  L"南男难"},
    {"bei3",  L"北"},
    {"feng1", L"风丰"},
    {"yu3",   L"雨语"},
    {"xue3",  L"雪"},
    {"xue2",  L"学"},
    {"hua1",  L"花"},
    {"cao3",  L"草"},
    {"shu4",  L"树书数"},
    {"lin2",  L"林临"},
    {"he2",   L"和河合"},
    {"hai3",  L"海"},
    {"di4",   L"地第"},
    {"cheng2",L"城成诚"},
    {"gong1", L"工公功"},
    {"zuo4",  L"作坐"},
    {"sheng1",L"生声升"},
    {"lao3",  L"老"},
    {"jiao4", L"教叫"},
    {"wen2",  L"文闻"},
    {"zi4",   L"字自"},
    {"dian4", L"电店"},
    {"nao3",  L"脑"},
    {"kai1",  L"开"},
    {"guan1", L"关"},
    {"kan4",  L"看"},
    {"ting1", L"听厅"},
    {"shuo1", L"说"},
    {"du2",   L"读独"},
    {"xie3",  L"写"},
    {"ji4",   L"记计季"},
    {"si1",   L"思私"},
    {"xiang3",L"想享"},
    {"zhi1",  L"知之支"},
    {"dao4",  L"道到"},
    {"ming2", L"名明"},
    {"xing2", L"行形"},
    {"cai2",  L"才材"},
    {"neng2", L"能"},
    {"hui4",  L"会汇"},
    {"yao4",  L"要药"},
    {"ke3",   L"可渴"},
    {"yi3",   L"以已"},
    {"ji2",   L"及集"},
    {"wei4",  L"为位未"},
    {"chu1",  L"出初"},
    {"ru4",   L"入"},
    {"hui2",  L"回"},
    {"lai2",  L"来"},
    {"qu4",   L"去趣"},
    {"ma1",   L"妈吗"},
    {"ma3",   L"马码"},
    {"ge4",   L"个各"},
    {"ge2",   L"格"},
    {"jin1",  L"今金"},
    {"nian2", L"年"},
};
#endif  // ROSPINYIN_BUILTIN_TABLE

}  // namespace

namespace {

// The IME class name handed to IMM32 through ImeInquire must fit in
// IMEINFOEX.wszUIClass[16] (15 chars + NUL). imm32!Imm32InquireIme copies it
// with StringCchCopyW into IMEDPI.szUIClass[16] and then calls
// GetClassInfoW() **on the truncated name**: the 17-character
// "RosPinyinUIServer" is cut to "RosPinyinUIServe", the lookup misses,
// Imm32InquireIme fails, imm32 FreeLibrary()s us and stamps fLoadFlag=1 on
// the layout. From outside that looks exactly like "the IME never loads" —
// no error, no trace line, and ImmGetProperty() returns 0. Hence the assert.
constexpr wchar_t kUiServerClass[] = L"RosPinyinUISrv";
static_assert(sizeof(kUiServerClass) / sizeof(wchar_t) - 1 <= 15,
              "UI server class name must fit IMEINFOEX.wszUIClass[16]");

// The persistence hook is void-returning; the host API reports success as a
// bool that the in-memory engine deliberately ignores (a failed write must
// never abort typing on a read-only system directory).
void persist_user_lexicon(const std::string& blob) {
    (void)save_user_lexicon(blob);
}

}  // namespace

// ---- identity and resources -------------------------------------------

PinyinScheme::PinyinScheme() : table_(load_pinyin_table()) {
    // M5: load the persisted self-learning lexicon and switch once. A
    // damaged blob is rejected by UserLexicon::deserialize and we simply
    // continue with an empty word list (AC4). The default switch is ON.
    const std::string blob = load_user_lexicon();
    if (!blob.empty()) user_lexicon_.deserialize(blob);
    user_lexicon_.set_save_hook(&persist_user_lexicon);
    // M6: the aggregate settings are the single source of truth. M5's
    // standalone sentence.cfg is migrated into the aggregate on first read:
    // when no settings file exists, honour the legacy switch value.
    settings_ = load_settings();
    if (load_settings_blob().empty()) {
        settings_.sentence_enabled = load_sentence_enabled();
    }
}

const wchar_t* PinyinScheme::ui_server_class() const {
    return kUiServerClass;
}

const wchar_t* PinyinScheme::composition_class() const {
    return L"RosPinyinComposition";
}

const wchar_t* PinyinScheme::candidate_class() const {
    return L"RosPinyinCandidate";
}

const wchar_t* PinyinScheme::toolbar_class() const {
    return L"RosPinyinToolbar";
}

const wchar_t* PinyinScheme::toolbar_label() const { return L"拼"; }

const wchar_t* PinyinScheme::toolbar_state_label(bool open) const {
    return open ? L"开" : L"关";
}

// ---- key policy ---------------------------------------------------------

// VK_OEM_7 (0xDE) is the apostrophe key on US layouts: a hard syllable
// separator in pinyin (xi'an).
constexpr std::uint32_t kVkOem7 = 0xDE;

char32_t PinyinScheme::input_char(std::uint32_t vk) const {
    if (vk >= 'A' && vk <= 'Z') return static_cast<char32_t>(vk - 'A' + 'a');
    if (vk >= 'a' && vk <= 'z') return static_cast<char32_t>(vk);
    if (vk == kVkOem7) return U'\'';
    return 0;
}

bool PinyinScheme::is_input_char(char32_t cp) const {
    return (cp >= U'a' && cp <= U'z') || cp == U'\'';
}

std::u32string PinyinScheme::punctuation(char32_t ch) const {
    // The table belongs to the framework so the future shape IME reuses it;
    // pinyin only declares that it wants Chinese punctuation.
    // M6: "force English punctuation" is a scheme setting (not a per-session
    // flag) so the router and the ownership gate see the same decision: an
    // empty result leaves the key to the application as halfwidth ASCII.
    if (settings_.force_english_punctuation) return {};
    return imfw::fullwidth_punctuation(ch);
}

int PinyinScheme::page_key(char32_t ch) const {
    using imfw::PageKeys;
    const bool back = (ch == U'-' || ch == U',');
    const bool forward = (ch == U'=' || ch == U'.');
    if (!back && !forward) return 0;
    switch (settings_.page_keys) {
    case PageKeys::CommaPeriod:
        return (ch == U',' || ch == U'.') ? (back ? -1 : 1) : 0;
    case PageKeys::DashEqual:
        return (ch == U'-' || ch == U'=') ? (back ? -1 : 1) : 0;
    case PageKeys::DashEqualCommaPeriod:
    default:
        return back ? -1 : 1;
    }
}

// ---- engine -------------------------------------------------------------

std::unique_ptr<imfw::Engine> PinyinScheme::create_engine() const {
    // U-mode index is NOT loaded here: PinyinSession calls the platform
    // loader lazily on the first 'u', keeping the DEF-033 startup path clean.
    return std::make_unique<PinyinSession>(table_, &user_lexicon_,
                                           settings_.sentence_enabled, nullptr,
                                           settings_.u_mode_enabled);
}

// ---- data ----------------------------------------------------------------

void add_reading(imfw::CodeTable& table, char32_t codepoint,
                 std::uint32_t rank, const std::string& reading) {
    table.add(codepoint, rank, reading, pinyin::syllable_of(reading));
}

#if defined(ROSPINYIN_BUILTIN_TABLE)
// Real loader: the 109 embedded readings, indexed. Only this configuration
// can answer "what does the engine do with no .dat and no fallback" with
// data; release builds never carry it.
void load_builtin_table(imfw::CodeTable& out) {
    for (const auto& item : kBuiltin) {
        if (item.chars == nullptr || item.chars[0] == L'\0') continue;
        std::uint32_t rank = 1000;
        for (const wchar_t* p = item.chars; *p != L'\0'; ++p) {
            // All characters here are BMP Hanzi: the wchar_t value is the
            // Unicode code point.
            add_reading(out, static_cast<char32_t>(*p), rank++, item.reading);
        }
    }
    out.build_index();
}
#else
// Symbol must survive in both configurations so host tests referencing it
// link either way. With the table compiled out, "loading the built-in
// table" is exactly "an empty table" — which is also what a release build
// without a .dat runs on (empty-table contract,
// tests/builtin_gate_test.cpp).
void load_builtin_table(imfw::CodeTable& out) {
    out.clear();
    out.build_index();
}
#endif  // ROSPINYIN_BUILTIN_TABLE

// ---- shared-UI identity --------------------------------------------------
// These names moved out of the framework so a second IME can register its own
// windows in the same process. The spellings are unchanged from the era when
// they were hardcoded in framework/platform/win32/ui/.
const wchar_t* PinyinScheme::soft_keyboard_class() const {
    return L"RosPinyinSoftKey";
}
const wchar_t* PinyinScheme::settings_dialog_class() const {
    return L"RosPinyinSettingsDlg";
}
const wchar_t* PinyinScheme::settings_title() const { return L"RosPinyin 设置"; }

const wchar_t* const* PinyinScheme::deferred_settings_items(
    std::size_t* count) const {
    static constexpr const wchar_t* kDeferred[] = {
        L"双拼", L"v 模式符号", L"自定义短语",
        L"简繁字符集", L"导入/导出词库", L"拼音纠错", L"模糊音",
    };
    if (count != nullptr) *count = sizeof(kDeferred) / sizeof(kDeferred[0]);
    return kDeferred;
}

const char* PinyinScheme::settings_file_stem() const {
    return "rospinyin-settings.dat";
}

// The framework calls this before rebuilding sessions (ImeConfigure success
// path): re-read the .dat (a config tool may have replaced it), keeping the
// old table alive for sessions from the previous generation.
void PinyinScheme::reload_data() const {
    table_ = load_pinyin_table();
    // M6: a settings change reaches live sessions through this hook too —
    // ImeConfigure's success path calls reload_sessions -> reload_data before
    // rebuilding every engine from settings() (AC3).
    settings_ = load_settings();
}

// M6: the aggregate settings are the single source of truth. The M5 sentence
// flag is now a view into settings_, so the old toggle path and the new dialog
// can never disagree about whether whole-sentence mode is on.
bool PinyinScheme::sentence_enabled() const { return settings_.sentence_enabled; }

void PinyinScheme::toggle_sentence_mode() const {
    settings_.sentence_enabled = !settings_.sentence_enabled;
    // Persist through the aggregate so a dialog read sees the same flag; the
    // legacy standalone switch is kept in sync for M5-era readers/tools.
    save_settings(settings_);
    save_sentence_enabled(settings_.sentence_enabled);
}

imfw::Settings PinyinScheme::settings() const { return settings_; }

// M6: the configure hook is now OPEN (the old default declined with FALSE,
// which is why reload_sessions never ran). The Win32 settings dialog calls
// this through ImeConfigure; re-reading the store here means an edit made by
// an external config tool takes effect on the next configure as well.
bool PinyinScheme::configure(void* parent) const {
    // `parent` is an opaque HWND on Win32; the platform UI seam owns the
    // dialog, this layer only owns the value object and its persistence.
    imfw::Settings edited = load_settings();
    if (imfw::edit_settings(parent, &edited)) {
        save_settings(edited);
        settings_ = edited;
    } else {
        // No UI (host test / non-Windows frontend) or Cancel: still pick up
        // an edit made by an external config tool, as before.
        settings_ = load_settings();
    }
    return true;
}

// R11: the dedicated punctuation button writes through the SAME aggregate
// settings blob as the dialog, so the two can never disagree after a reload.
// A failed atomic write is deliberately ignored: the in-memory flag still
// applies to this process (same policy as the user lexicon save hook).
bool PinyinScheme::toggle_punctuation_mode() const {
    settings_.force_english_punctuation = !settings_.force_english_punctuation;
    (void)save_settings(settings_);
    return settings_.force_english_punctuation;
}

// R15: the width button and Ctrl+Shift+Space share this persisted hook, so a
// click survives focus changes and a new session starts in the same width.
bool PinyinScheme::toggle_character_width() const {
    settings_.fullwidth = !settings_.fullwidth;
    (void)save_settings(settings_);
    return settings_.fullwidth;
}

// R12: the brand colour is a scheme property, not a framework default. The
// Win32 toolbar/soft-keyboard painter consumes it; 0x00RRGGBB = #B80259.
std::uint32_t PinyinScheme::accent_rgb() const noexcept { return 0x00B80259; }

}  // namespace rospinyin
