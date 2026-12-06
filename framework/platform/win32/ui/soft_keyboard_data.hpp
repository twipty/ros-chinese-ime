// imfw - reusable IMM32 input-method framework for ReactOS
// SPDX-License-Identifier: MIT
// See LICENSE and NOTICE.txt at the repository root.
//
// LAYER (2026-12-02): Win32 UI data, not an imfw contract. 25 pages are
// transcribed from docs/../参照品A软键盘键面对照表.md; the flower-script page
// is deliberately omitted (owner 2026-12-03). No Win32 VK code, GDI call or
// keyboard-hook logic lives here.
//
// R23 (2026-12-04): the old 13 row-major symbol tables were replaced by the
// reference-A physical-key layout. Every symbol page has exactly 48 entries
// in kPrintableSlots order; blank reference keys fall back to their physical
// character so every displayed key remains live. Optional alt_label/alt_text
// carries the gray/upper layer (Greek, Russian, kana, numerals, box drawing,
// Chinese numerals, Latin special).
//
// 2026-12-06 (owner layout rework): only the first kPrimarySoftKeyPageCount
// pages are shown as tabs, in TWO rows of NINE cells, with an extra "其他"
// dropdown in the last cell for the rest. Five tab labels are shortened.
// Every page's space key has an empty face and emits exactly one U+0020 —
// no other symbol may be mapped there.

#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

namespace imfw {

enum class SoftKeyPage : int {

    Pc = 0,
    Greek = 1,
    Russian = 2,
    Zhuyin = 3,
    Pinyin = 4,
    Hira = 5,
    Kata = 6,
    Punctuation = 7,
    Numerals = 8,
    Math = 9,
    BoxDrawing = 10,
    ChineseNum = 11,
    Special = 12,
    Ipa = 13,
    Cards = 14,
    Mahjong = 15,
    Music = 16,
    Units = 17,
    Currency = 18,
    SuperSub = 19,
    Arrows = 20,
    Korean = 21,
    LatinSpecial = 22,
    Runic = 23,
    Hebrew = 24,
};

struct SoftKeyEntry {
    const char32_t* label;      // main (black / lower) glyph
    const char32_t* text;       // text emitted in lower case
    const char32_t* alt_label = nullptr;  // optional gray / upper layer
    const char32_t* alt_text = nullptr;
};

inline constexpr int kSoftKeyPageCount = 25;

// 2026-12-06: two rows of NINE tab cells. 17 commonly used pages remain on
// the strip; the remaining 8 live behind the "其他" dropdown. The 18th strip
// cell is the dropdown itself, so the UI draws 18 cells (2 rows x 9).
inline constexpr int kPrimarySoftKeyPageCount = 17;
inline constexpr int kSoftKeyTabCellCount = kPrimarySoftKeyPageCount + 1;
inline constexpr int kOtherTabIndex = kPrimarySoftKeyPageCount;

inline constexpr const wchar_t* const kSoftKeyTabLabels[kSoftKeyPageCount] = {

    L"PC", L"希腊", L"俄文", L"注音", L"拼音", L"平假", L"片假",
    L"标点", L"序号", L"数学", L"制表", L"数字", L"特殊", L"音标",
    L"纸牌", L"麻将", L"音乐", L"单位", L"货币", L"上下标", L"箭头",
    L"韩文", L"拉丁", L"卢恩", L"希伯来",
};

inline int soft_key_page_count() noexcept { return kSoftKeyPageCount; }

inline const wchar_t* soft_key_page_name(SoftKeyPage page) noexcept {
    const int index = static_cast<int>(page);
    return index >= 0 && index < kSoftKeyPageCount ? kSoftKeyTabLabels[index]
                                                   : nullptr;
}

inline const wchar_t* soft_key_tab_label(int index) noexcept {
    return index >= 0 && index < kSoftKeyPageCount ? kSoftKeyTabLabels[index]
                                                   : nullptr;
}

inline bool soft_key_page_is_primary(int index) noexcept {
    return index >= 0 && index < kPrimarySoftKeyPageCount;
}

inline const wchar_t* soft_key_page_sample(SoftKeyPage page) noexcept {
    switch (page) {

    case SoftKeyPage::Pc: return L"asdfghjkl;";
    case SoftKeyPage::Greek: return L"αβγδε";
    case SoftKeyPage::Russian: return L"абвгд";
    case SoftKeyPage::Zhuyin: return L"ㄅㄆㄇㄈ";
    case SoftKeyPage::Pinyin: return L"āáǎàēé";
    case SoftKeyPage::Hira: return L"あいうえお";
    case SoftKeyPage::Kata: return L"アイウエオ";
    case SoftKeyPage::Punctuation: return L"。，、；：？！";
    case SoftKeyPage::Numerals: return L"ⅠⅡⅢ①";
    case SoftKeyPage::Math: return L"±×÷∑√";
    case SoftKeyPage::BoxDrawing: return L"┌┐├┤";
    case SoftKeyPage::ChineseNum: return L"壹贰千万兆";
    case SoftKeyPage::Special: return L"§№☆★○●";
    case SoftKeyPage::Ipa: return L"pbmnɸβ";
    case SoftKeyPage::Cards: return L"🂡🂱🃁";
    case SoftKeyPage::Mahjong: return L"🀀🀍🀚";
    case SoftKeyPage::Music: return L"𝄀𝄍𝄚";
    case SoftKeyPage::Units: return L"㎡㎢㏊";
    case SoftKeyPage::Currency: return L"$€ƒ£";
    case SoftKeyPage::SuperSub: return L"ⁿⁱ⁰¹";
    case SoftKeyPage::Arrows: return L"←↑→↓";
    case SoftKeyPage::Korean: return L"ㄱㄲㄳㄴ";
    case SoftKeyPage::LatinSpecial: return L"àÀáÁ";
    case SoftKeyPage::Runic: return L"ᚠᚡᚢ";
    case SoftKeyPage::Hebrew: return L"אבגד";
    default: return nullptr;
    }
}

enum class SoftKeyCase : int { Lower = 0, Upper = 1 };

inline char32_t soft_key_upper_char(char32_t cp) noexcept {
    if (cp >= U'a' && cp <= U'z') return cp - 0x20;
    if (cp >= U'\u03B1' && cp <= U'\u03C1') return cp - 0x20;
    if (cp == U'\u03C2' || cp == U'\u03C3') return U'\u03A3';
    if (cp >= U'\u03C4' && cp <= U'\u03C9') return cp - 0x20;
    if (cp >= U'\u0430' && cp <= U'\u044F') return cp - 0x20;
    if (cp == U'\u0451') return U'\u0401';
    return cp;
}

inline char32_t soft_key_lower_char(char32_t cp) noexcept {
    if (cp >= U'A' && cp <= U'Z') return cp + 0x20;
    if (cp >= U'\u0391' && cp <= U'\u03A1') return cp + 0x20;
    if (cp == U'\u03A3') return U'\u03C3';
    if (cp >= U'\u03A4' && cp <= U'\u03A9') return cp + 0x20;
    if (cp >= U'\u0410' && cp <= U'\u042F') return cp + 0x20;
    if (cp == U'\u0401') return U'\u0451';
    return cp;
}

inline char32_t soft_key_case_char(char32_t cp, SoftKeyCase key_case) noexcept {
    return key_case == SoftKeyCase::Upper ? soft_key_upper_char(cp)
                                          : soft_key_lower_char(cp);
}

inline std::u32string soft_key_case_text(const char32_t* text,
                                         SoftKeyCase key_case) {
    std::u32string out;
    if (text == nullptr) return out;
    for (const char32_t* p = text; *p != U'\0'; ++p)
        out.push_back(soft_key_case_char(*p, key_case));
    return out;
}

inline std::u32string soft_key_literal(const char32_t* text) {
    std::u32string out;
    if (text == nullptr) return out;
    for (const char32_t* p = text; *p != U'\0'; ++p) out.push_back(*p);
    return out;
}

inline std::u32string soft_key_entry_text(const SoftKeyEntry* entry,
                                          SoftKeyCase key_case) {
    if (entry == nullptr) return {};
    if (key_case == SoftKeyCase::Upper && entry->alt_text != nullptr &&
        entry->alt_text[0] != U'\0')
        return soft_key_literal(entry->alt_text);
    return soft_key_case_text(entry->text, key_case);
}

inline std::u32string soft_key_entry_label(const SoftKeyEntry* entry,
                                           SoftKeyCase key_case) {
    if (entry == nullptr) return {};
    if (entry->label == nullptr) return soft_key_entry_text(entry, key_case);
    if (key_case == SoftKeyCase::Upper && entry->alt_label != nullptr &&
        entry->alt_label[0] != U'\0')
        return soft_key_literal(entry->alt_label);
    return soft_key_case_text(entry->label, key_case);
}

inline std::u32string soft_key_entry_alt_label(const SoftKeyEntry* entry,
                                               SoftKeyCase key_case) {
    if (entry == nullptr || entry->alt_label == nullptr) return {};
    const char32_t* opposite = key_case == SoftKeyCase::Upper ? entry->label
                                                              : entry->alt_label;
    return soft_key_literal(opposite);
}

struct SoftKeySlot { int row; int x; int width; };

inline constexpr int kSoftKeySlotCount = 57;
inline constexpr int kSoftKeyRowCount = 5;
inline constexpr int kSoftKeyUnitsPerRow = 30;

inline constexpr SoftKeySlot kSoftKeySlots[kSoftKeySlotCount] = {
    {0,0,2},{0,2,2},{0,4,2},{0,6,2},{0,8,2},{0,10,2},{0,12,2},{0,14,2},
    {0,16,2},{0,18,2},{0,20,2},{0,22,2},{0,24,2},{0,26,4},
    {1,0,4},{1,4,2},{1,6,2},{1,8,2},{1,10,2},{1,12,2},{1,14,2},{1,16,2},
    {1,18,2},{1,20,2},{1,22,2},{1,24,2},{1,26,2},{1,28,2},
    {2,0,3},{2,3,2},{2,5,2},{2,7,2},{2,9,2},{2,11,2},{2,13,2},{2,15,2},
    {2,17,2},{2,19,2},{2,21,2},{2,23,2},{2,25,5},
    {3,0,4},{3,4,2},{3,6,2},{3,8,2},{3,10,2},{3,12,2},{3,14,2},{3,16,2},
    {3,18,2},{3,20,2},{3,22,2},{3,24,6},
    {4,0,3},{4,3,3},{4,6,20},{4,26,4},
};

inline constexpr const char32_t* const kSoftKeyLabels[kSoftKeySlotCount] = {
    U"`",U"1",U"2",U"3",U"4",U"5",U"6",U"7",U"8",U"9",U"0",U"-",U"=",U"Bksp",
    U"Tab",U"Q",U"W",U"E",U"R",U"T",U"Y",U"U",U"I",U"O",U"P",U"[",U"]",U"\\",
    U"Caps",U"A",U"S",U"D",U"F",U"G",U"H",U"J",U"K",U"L",U";",U"'",U"Enter",
    U"Shift",U"Z",U"X",U"C",U"V",U"B",U"N",U"M",U",",U".",U"/",U"RShift",
    U"Ins",U"Del",U"",U"Esc",
};

static_assert(sizeof(kSoftKeySlots)/sizeof(kSoftKeySlots[0]) == kSoftKeySlotCount,
              "slot outline drifted");
static_assert(sizeof(kSoftKeyLabels)/sizeof(kSoftKeyLabels[0]) == kSoftKeySlotCount,
              "label table drifted");

inline const SoftKeySlot* soft_key_slot(std::size_t i) noexcept {
    return i < kSoftKeySlotCount ? &kSoftKeySlots[i] : nullptr;
}
inline const char32_t* soft_key_label(std::size_t i) noexcept {
    return i < kSoftKeySlotCount ? kSoftKeyLabels[i] : nullptr;
}

enum class SoftKeyVirtualKey : int {
    None=0, Backspace, Tab, CapsLock, Enter, Shift, RightShift, Insert, Delete, Escape,
};

inline SoftKeyVirtualKey soft_key_virtual_key(std::size_t slot) noexcept {
    switch (slot) {
    case 13: return SoftKeyVirtualKey::Backspace;
    case 14: return SoftKeyVirtualKey::Tab;
    case 28: return SoftKeyVirtualKey::CapsLock;
    case 40: return SoftKeyVirtualKey::Enter;
    case 41: return SoftKeyVirtualKey::Shift;
    case 52: return SoftKeyVirtualKey::RightShift;
    case 53: return SoftKeyVirtualKey::Insert;
    case 54: return SoftKeyVirtualKey::Delete;
    case 56: return SoftKeyVirtualKey::Escape;
    default: return SoftKeyVirtualKey::None;
    }
}

enum class SoftKeyPhysicalKey : int {
    None=0, Backspace, Backquote,
    Digit1,Digit2,Digit3,Digit4,Digit5,Digit6,Digit7,Digit8,Digit9,Digit0,
    Minus,Equal,Tab,Q,W,E,R,T,Y,U,I,O,P,BracketLeft,BracketRight,Backslash,
    CapsLock,A,S,D,F,G,H,J,K,L,Semicolon,Quote,Enter,Shift,
    Z,X,C,V,B,N,M,Comma,Period,Slash,RightShift,Insert,Delete,Space,Escape,
};

inline SoftKeyPhysicalKey soft_key_physical_key(std::size_t slot) noexcept {
    switch (slot) {
    case 0: return SoftKeyPhysicalKey::Backquote;
    case 1: return SoftKeyPhysicalKey::Digit1;
    case 2: return SoftKeyPhysicalKey::Digit2;
    case 3: return SoftKeyPhysicalKey::Digit3;
    case 4: return SoftKeyPhysicalKey::Digit4;
    case 5: return SoftKeyPhysicalKey::Digit5;
    case 6: return SoftKeyPhysicalKey::Digit6;
    case 7: return SoftKeyPhysicalKey::Digit7;
    case 8: return SoftKeyPhysicalKey::Digit8;
    case 9: return SoftKeyPhysicalKey::Digit9;
    case 10: return SoftKeyPhysicalKey::Digit0;
    case 11: return SoftKeyPhysicalKey::Minus;
    case 12: return SoftKeyPhysicalKey::Equal;
    case 13: return SoftKeyPhysicalKey::Backspace;
    case 14: return SoftKeyPhysicalKey::Tab;
    case 25: return SoftKeyPhysicalKey::BracketLeft;
    case 26: return SoftKeyPhysicalKey::BracketRight;
    case 27: return SoftKeyPhysicalKey::Backslash;
    case 28: return SoftKeyPhysicalKey::CapsLock;
    case 38: return SoftKeyPhysicalKey::Semicolon;
    case 39: return SoftKeyPhysicalKey::Quote;
    case 40: return SoftKeyPhysicalKey::Enter;
    case 41: return SoftKeyPhysicalKey::Shift;
    case 49: return SoftKeyPhysicalKey::Comma;
    case 50: return SoftKeyPhysicalKey::Period;
    case 51: return SoftKeyPhysicalKey::Slash;
    case 52: return SoftKeyPhysicalKey::RightShift;
    case 53: return SoftKeyPhysicalKey::Insert;
    case 54: return SoftKeyPhysicalKey::Delete;
    case 55: return SoftKeyPhysicalKey::Space;
    case 56: return SoftKeyPhysicalKey::Escape;
    default: break;
    }
    if (slot >= 15 && slot <= 24)
        return static_cast<SoftKeyPhysicalKey>(
            static_cast<int>(SoftKeyPhysicalKey::Q) + (slot - 15));
    if (slot >= 29 && slot <= 37)
        return static_cast<SoftKeyPhysicalKey>(
            static_cast<int>(SoftKeyPhysicalKey::A) + (slot - 29));
    if (slot >= 42 && slot <= 48)
        return static_cast<SoftKeyPhysicalKey>(
            static_cast<int>(SoftKeyPhysicalKey::Z) + (slot - 42));
    return SoftKeyPhysicalKey::None;
}

inline SoftKeyPhysicalKey soft_key_physical_at(std::size_t slot) noexcept {
    return slot < kSoftKeySlotCount ? soft_key_physical_key(slot)
                                    : SoftKeyPhysicalKey::None;
}
inline int soft_key_slot_for_physical(SoftKeyPhysicalKey key) noexcept {
    if (key == SoftKeyPhysicalKey::None) return -1;
    for (std::size_t slot = 0; slot < kSoftKeySlotCount; ++slot)
        if (soft_key_physical_key(slot) == key) return static_cast<int>(slot);
    return -1;
}

// Win32 VK values for A..Z are the ASCII uppercase code points. This mapping
// is kept OS-header-free so the host test can pin every letter: the previous
// in-TU table indexed a QWERTY-ordered array with an A..Z offset and silently
// shifted all 26 letters. An explicit switch removes that whole class of bug.
inline SoftKeyPhysicalKey soft_key_physical_from_ascii_upper(int ch) noexcept {
    switch (ch) {
    case 'A': return SoftKeyPhysicalKey::A;
    case 'B': return SoftKeyPhysicalKey::B;
    case 'C': return SoftKeyPhysicalKey::C;
    case 'D': return SoftKeyPhysicalKey::D;
    case 'E': return SoftKeyPhysicalKey::E;
    case 'F': return SoftKeyPhysicalKey::F;
    case 'G': return SoftKeyPhysicalKey::G;
    case 'H': return SoftKeyPhysicalKey::H;
    case 'I': return SoftKeyPhysicalKey::I;
    case 'J': return SoftKeyPhysicalKey::J;
    case 'K': return SoftKeyPhysicalKey::K;
    case 'L': return SoftKeyPhysicalKey::L;
    case 'M': return SoftKeyPhysicalKey::M;
    case 'N': return SoftKeyPhysicalKey::N;
    case 'O': return SoftKeyPhysicalKey::O;
    case 'P': return SoftKeyPhysicalKey::P;
    case 'Q': return SoftKeyPhysicalKey::Q;
    case 'R': return SoftKeyPhysicalKey::R;
    case 'S': return SoftKeyPhysicalKey::S;
    case 'T': return SoftKeyPhysicalKey::T;
    case 'U': return SoftKeyPhysicalKey::U;
    case 'V': return SoftKeyPhysicalKey::V;
    case 'W': return SoftKeyPhysicalKey::W;
    case 'X': return SoftKeyPhysicalKey::X;
    case 'Y': return SoftKeyPhysicalKey::Y;
    case 'Z': return SoftKeyPhysicalKey::Z;
    default:  return SoftKeyPhysicalKey::None;
    }
}

namespace soft_keyboard_detail {

// PC page keeps its curated slot map; all other pages use kPrintableSlots
// row-major order; every symbol page now fills all 48 printable slots.
inline constexpr std::int16_t kPcSlotMap[kSoftKeySlotCount] = {
      37,  0,  1,  2,  3,  4,  5,  6,  7,  8,  9, 38, 39, -1,
      -1, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 40, 41, 42,
      -1, 20, 21, 22, 23, 24, 25, 26, 27, 28, 43, 44, -1,
      -1, 29, 30, 31, 32, 33, 34, 35, 45, 46, 47, -1,
      -1, -1, 36, -1,
};
inline constexpr std::size_t kPrintableSlots[] = {
    0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12,
    15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27,
    29, 30, 31, 32, 33, 34, 35, 36, 37, 38, 39,
    42, 43, 44, 45, 46, 47, 48, 49, 50, 51, 55,
};
inline constexpr std::size_t kPrintableSlotCount =
    sizeof(kPrintableSlots)/sizeof(kPrintableSlots[0]);

inline constexpr SoftKeyEntry kPc[] = {
        {U"1", U"1", U"!", U"!"},
        {U"2", U"2", U"@", U"@"},
        {U"3", U"3", U"#", U"#"},
        {U"4", U"4", U"$", U"$"},
        {U"5", U"5", U"%", U"%"},
        {U"6", U"6", U"^", U"^"},
        {U"7", U"7", U"&", U"&"},
        {U"8", U"8", U"*", U"*"},
        {U"9", U"9", U"(", U"("},
        {U"0", U"0", U")", U")"},
        {U"q", U"q"},
        {U"w", U"w"},
        {U"e", U"e"},
        {U"r", U"r"},
        {U"t", U"t"},
        {U"y", U"y"},
        {U"u", U"u"},
        {U"i", U"i"},
        {U"o", U"o"},
        {U"p", U"p"},
        {U"a", U"a"},
        {U"s", U"s"},
        {U"d", U"d"},
        {U"f", U"f"},
        {U"g", U"g"},
        {U"h", U"h"},
        {U"j", U"j"},
        {U"k", U"k"},
        {U"l", U"l"},
        {U"z", U"z"},
        {U"x", U"x"},
        {U"c", U"c"},
        {U"v", U"v"},
        {U"b", U"b"},
        {U"n", U"n"},
        {U"m", U"m"},
        {U" ", U" "},
        {U"`", U"`", U"", U""},
        {U"-", U"-", U"_", U"_"},
        {U"=", U"=", U"+", U"+"},
        {U"[", U"[", U"{", U"{"},
        {U"]", U"]", U"}", U"}"},
        {U"\\", U"\\", U"|", U"|"},
        {U";", U";", U":", U":"},
        {U"'", U"'", U"\"", U"\""},
        {U",", U",", U"<", U"<"},
        {U".", U".", U">", U">"},
        {U"/", U"/", U"?", U"?"},
};

inline constexpr SoftKeyEntry kGreek[] = {
        {U"`", U"`"},
        {U"1", U"1"},
        {U"2", U"2"},
        {U"3", U"3"},
        {U"4", U"4"},
        {U"5", U"5"},
        {U"6", U"6"},
        {U"7", U"7"},
        {U"8", U"8"},
        {U"9", U"9"},
        {U"0", U"0"},
        {U"-", U"-"},
        {U"=", U"="},
        {U"\u03B1", U"\u03B1", U"\u0391", U"\u0391"},
        {U"\u03B2", U"\u03B2", U"\u0392", U"\u0392"},
        {U"\u03B3", U"\u03B3", U"\u0393", U"\u0393"},
        {U"\u03B4", U"\u03B4", U"\u0394", U"\u0394"},
        {U"\u03B5", U"\u03B5", U"\u0395", U"\u0395"},
        {U"\u03B6", U"\u03B6", U"\u0396", U"\u0396"},
        {U"\u03B7", U"\u03B7", U"\u0397", U"\u0397"},
        {U"\u03B8", U"\u03B8", U"\u0398", U"\u0398"},
        {U"\u03B9", U"\u03B9", U"\u0399", U"\u0399"},
        {U"p", U"p"},
        {U"[", U"["},
        {U"]", U"]"},
        {U"\\", U"\\"},
        {U"\u03BA", U"\u03BA", U"\u039A", U"\u039A"},
        {U"\u03BB", U"\u03BB", U"\u039B", U"\u039B"},
        {U"\u03BC", U"\u03BC", U"\u039C", U"\u039C"},
        {U"\u03BD", U"\u03BD", U"\u039D", U"\u039D"},
        {U"\u03BE", U"\u03BE", U"\u039E", U"\u039E"},
        {U"\u03BF", U"\u03BF", U"\u039F", U"\u039F"},
        {U"\u03C0", U"\u03C0", U"\u03A0", U"\u03A0"},
        {U"\u03C1", U"\u03C1", U"\u03A1", U"\u03A1"},
        {U"l", U"l"},
        {U";", U";"},
        {U"'", U"'"},
        {U"\u03C3", U"\u03C3", U"\u03A3", U"\u03A3"},
        {U"\u03C4", U"\u03C4", U"\u03A4", U"\u03A4"},
        {U"\u03C5", U"\u03C5", U"\u03A5", U"\u03A5"},
        {U"\u03C6", U"\u03C6", U"\u03A6", U"\u03A6"},
        {U"\u03C7", U"\u03C7", U"\u03A7", U"\u03A7"},
        {U"\u03C8", U"\u03C8", U"\u03A8", U"\u03A8"},
        {U"\u03C9", U"\u03C9", U"\u03A9", U"\u03A9"},
        {U",", U","},
        {U".", U"."},
        {U"/", U"/"},
        {U" ", U" "},
};

inline constexpr SoftKeyEntry kRussian[] = {
        {U"`", U"`"},
        {U"1", U"1"},
        {U"2", U"2"},
        {U"3", U"3"},
        {U"4", U"4"},
        {U"5", U"5"},
        {U"6", U"6"},
        {U"7", U"7"},
        {U"8", U"8"},
        {U"9", U"9"},
        {U"0", U"0"},
        {U"-", U"-"},
        {U"=", U"="},
        {U"\u0430", U"\u0430", U"\u0410", U"\u0410"},
        {U"\u0431", U"\u0431", U"\u0411", U"\u0411"},
        {U"\u0432", U"\u0432", U"\u0412", U"\u0412"},
        {U"\u0433", U"\u0433", U"\u0413", U"\u0413"},
        {U"\u0434", U"\u0434", U"\u0414", U"\u0414"},
        {U"\u0435", U"\u0435", U"\u0415", U"\u0415"},
        {U"\u0451", U"\u0451", U"\u0401", U"\u0401"},
        {U"\u0436", U"\u0436", U"\u0416", U"\u0416"},
        {U"\u0437", U"\u0437", U"\u0417", U"\u0417"},
        {U"\u0438", U"\u0438", U"\u0418", U"\u0418"},
        {U"\u0439", U"\u0439", U"\u0419", U"\u0419"},
        {U"\u043A", U"\u043A", U"\u041A", U"\u041A"},
        {U"\\", U"\\"},
        {U"\u043B", U"\u043B", U"\u041B", U"\u041B"},
        {U"\u043C", U"\u043C", U"\u041C", U"\u041C"},
        {U"\u043D", U"\u043D", U"\u041D", U"\u041D"},
        {U"\u043E", U"\u043E", U"\u041E", U"\u041E"},
        {U"\u043F", U"\u043F", U"\u041F", U"\u041F"},
        {U"\u0440", U"\u0440", U"\u0420", U"\u0420"},
        {U"\u0441", U"\u0441", U"\u0421", U"\u0421"},
        {U"\u0442", U"\u0442", U"\u0422", U"\u0422"},
        {U"\u0443", U"\u0443", U"\u0423", U"\u0423"},
        {U"\u0444", U"\u0444", U"\u0424", U"\u0424"},
        {U"\u0445", U"\u0445", U"\u0425", U"\u0425"},
        {U"\u0446", U"\u0446", U"\u0426", U"\u0426"},
        {U"\u0447", U"\u0447", U"\u0427", U"\u0427"},
        {U"\u0448", U"\u0448", U"\u0428", U"\u0428"},
        {U"\u0449", U"\u0449", U"\u0429", U"\u0429"},
        {U"\u044A", U"\u044A", U"\u042A", U"\u042A"},
        {U"\u044B", U"\u044B", U"\u042B", U"\u042B"},
        {U"\u044C", U"\u044C", U"\u042C", U"\u042C"},
        {U"\u044D", U"\u044D", U"\u042D", U"\u042D"},
        {U"\u044E", U"\u044E", U"\u042E", U"\u042E"},
        {U"\u044F", U"\u044F", U"\u042F", U"\u042F"},
        {U" ", U" "},
};

inline constexpr SoftKeyEntry kZhuyin[] = {
        {U"`", U"`"},
        {U"\u3105", U"\u3105"},
        {U"\u3109", U"\u3109"},
        {U"\u02C7", U"\u02C7"},
        {U"\u02CB", U"\u02CB"},
        {U"\u3113", U"\u3113"},
        {U"\u02CA", U"\u02CA"},
        {U"\u00B7", U"\u00B7"},
        {U"\u311A", U"\u311A"},
        {U"\u311E", U"\u311E"},
        {U"\u3122", U"\u3122"},
        {U"\u3126", U"\u3126"},
        {U"\u02C9", U"\u02C9"},
        {U"\u3106", U"\u3106"},
        {U"\u310A", U"\u310A"},
        {U"\u310D", U"\u310D"},
        {U"\u3110", U"\u3110"},
        {U"\u3114", U"\u3114"},
        {U"\u3117", U"\u3117"},
        {U"\u3127", U"\u3127"},
        {U"\u311B", U"\u311B"},
        {U"\u311F", U"\u311F"},
        {U"\u3123", U"\u3123"},
        {U"[", U"["},
        {U"]", U"]"},
        {U"\\", U"\\"},
        {U"\u3107", U"\u3107"},
        {U"\u310B", U"\u310B"},
        {U"\u310E", U"\u310E"},
        {U"\u3111", U"\u3111"},
        {U"\u3115", U"\u3115"},
        {U"\u3118", U"\u3118"},
        {U"\u3128", U"\u3128"},
        {U"\u311C", U"\u311C"},
        {U"\u3120", U"\u3120"},
        {U"\u3124", U"\u3124"},
        {U"'", U"'"},
        {U"\u3108", U"\u3108"},
        {U"\u310C", U"\u310C"},
        {U"\u310F", U"\u310F"},
        {U"\u3112", U"\u3112"},
        {U"\u3116", U"\u3116"},
        {U"\u3119", U"\u3119"},
        {U"\u3129", U"\u3129"},
        {U"\u311D", U"\u311D"},
        {U"\u3121", U"\u3121"},
        {U"\u3125", U"\u3125"},
        {U" ", U" "},
};

inline constexpr SoftKeyEntry kPinyin[] = {
        {U"`", U"`"},
        {U"1", U"1"},
        {U"2", U"2"},
        {U"3", U"3"},
        {U"4", U"4"},
        {U"5", U"5"},
        {U"6", U"6"},
        {U"7", U"7"},
        {U"8", U"8"},
        {U"9", U"9"},
        {U"0", U"0"},
        {U"-", U"-"},
        {U"=", U"="},
        {U"\u0101", U"\u0101"},
        {U"\u00E1", U"\u00E1"},
        {U"\u01CE", U"\u01CE"},
        {U"\u00E0", U"\u00E0"},
        {U"t", U"t"},
        {U"\u014D", U"\u014D"},
        {U"\u00F3", U"\u00F3"},
        {U"\u01D2", U"\u01D2"},
        {U"\u00F2", U"\u00F2"},
        {U"p", U"p"},
        {U"\u00EA", U"\u00EA"},
        {U"]", U"]"},
        {U"\\", U"\\"},
        {U"\u0113", U"\u0113"},
        {U"\u00E9", U"\u00E9"},
        {U"\u011B", U"\u011B"},
        {U"\u00E8", U"\u00E8"},
        {U"g", U"g"},
        {U"\u012B", U"\u012B"},
        {U"\u00ED", U"\u00ED"},
        {U"\u01D0", U"\u01D0"},
        {U"\u00EC", U"\u00EC"},
        {U";", U";"},
        {U"'", U"'"},
        {U"\u016B", U"\u016B"},
        {U"\u00FA", U"\u00FA"},
        {U"\u01D4", U"\u01D4"},
        {U"\u00F9", U"\u00F9"},
        {U"b", U"b"},
        {U"\u01D6", U"\u01D6"},
        {U"\u01D8", U"\u01D8"},
        {U"\u01DA", U"\u01DA"},
        {U"\u01DC", U"\u01DC"},
        {U"\u00FC", U"\u00FC"},
        {U" ", U" "},
};

inline constexpr SoftKeyEntry kHira[] = {
        {U"\u3042", U"\u3042", U"\u3041", U"\u3041"},
        {U"\u3044", U"\u3044", U"\u3043", U"\u3043"},
        {U"\u3046", U"\u3046", U"\u3045", U"\u3045"},
        {U"\u3048", U"\u3048", U"\u3047", U"\u3047"},
        {U"\u304A", U"\u304A", U"\u3049", U"\u3049"},
        {U"\u304B", U"\u304B", U"\u304C", U"\u304C"},
        {U"\u304D", U"\u304D", U"\u304E", U"\u304E"},
        {U"\u304F", U"\u304F", U"\u3050", U"\u3050"},
        {U"\u3051", U"\u3051", U"\u3052", U"\u3052"},
        {U"\u3053", U"\u3053", U"\u3054", U"\u3054"},
        {U"0", U"0"},
        {U"\u3093", U"\u3093", U"\u3093", U"\u3093"},
        {U"=", U"="},
        {U"\u3055", U"\u3055", U"\u3056", U"\u3056"},
        {U"\u3057", U"\u3057", U"\u3058", U"\u3058"},
        {U"\u3059", U"\u3059", U"\u305A", U"\u305A"},
        {U"\u305B", U"\u305B", U"\u305C", U"\u305C"},
        {U"\u305D", U"\u305D", U"\u305E", U"\u305E"},
        {U"\u305F", U"\u305F", U"\u3060", U"\u3060"},
        {U"\u3061", U"\u3061", U"\u3062", U"\u3062"},
        {U"\u3064", U"\u3064", U"\u3065", U"\u3065"},
        {U"\u3063", U"\u3063", U"_", U"_"},
        {U"\u3066", U"\u3066", U"\u3067", U"\u3067"},
        {U"\u3068", U"\u3068", U"\u3069", U"\u3069"},
        {U"\u3090", U"\u3090", U"_", U"_"},
        {U"\\", U"\\"},
        {U"\u306A", U"\u306A", U"\u3070", U"\u3070"},
        {U"\u306B", U"\u306B", U"\u3073", U"\u3073"},
        {U"\u306C", U"\u306C", U"\u3076", U"\u3076"},
        {U"\u306D", U"\u306D", U"\u3079", U"\u3079"},
        {U"\u306E", U"\u306E", U"\u307C", U"\u307C"},
        {U"\u306F", U"\u306F", U"\u3071", U"\u3071"},
        {U"\u3072", U"\u3072", U"\u3074", U"\u3074"},
        {U"\u3075", U"\u3075", U"\u3077", U"\u3077"},
        {U"\u3078", U"\u3078", U"\u307A", U"\u307A"},
        {U"\u307B", U"\u307B", U"\u307D", U"\u307D"},
        {U"\u3091", U"\u3091", U"_", U"_"},
        {U"\u307E", U"\u307E", U"\u3089", U"\u3089"},
        {U"\u307F", U"\u307F", U"\u308A", U"\u308A"},
        {U"\u3080", U"\u3080", U"\u308B", U"\u308B"},
        {U"\u3081", U"\u3081", U"\u308C", U"\u308C"},
        {U"\u3082", U"\u3082", U"\u308D", U"\u308D"},
        {U"\u3084", U"\u3084", U"\u3083", U"\u3083"},
        {U"\u3086", U"\u3086", U"\u3085", U"\u3085"},
        {U"\u3088", U"\u3088", U"\u3087", U"\u3087"},
        {U"\u308F", U"\u308F", U"\u308E", U"\u308E"},
        {U"\u3092", U"\u3092", U"_", U"_"},
        {U" ", U" "},
};

inline constexpr SoftKeyEntry kKata[] = {
        {U"\u30A2", U"\u30A2", U"\u30A1", U"\u30A1"},
        {U"\u30A4", U"\u30A4", U"\u30A3", U"\u30A3"},
        {U"\u30A6", U"\u30A6", U"\u30A5", U"\u30A5"},
        {U"\u30A8", U"\u30A8", U"\u30A7", U"\u30A7"},
        {U"\u30AA", U"\u30AA", U"\u30A9", U"\u30A9"},
        {U"\u30AB", U"\u30AB", U"\u30AC", U"\u30AC"},
        {U"\u30AD", U"\u30AD", U"\u30AE", U"\u30AE"},
        {U"\u30AF", U"\u30AF", U"\u30B0", U"\u30B0"},
        {U"\u30B1", U"\u30B1", U"\u30B2", U"\u30B2"},
        {U"\u30B3", U"\u30B3", U"\u30B4", U"\u30B4"},
        {U"0", U"0"},
        {U"\u30F3", U"\u30F3", U"\u30F3", U"\u30F3"},
        {U"=", U"="},
        {U"\u30B5", U"\u30B5", U"\u30B6", U"\u30B6"},
        {U"\u30B7", U"\u30B7", U"\u30B8", U"\u30B8"},
        {U"\u30B9", U"\u30B9", U"\u30BA", U"\u30BA"},
        {U"\u30BB", U"\u30BB", U"\u30BC", U"\u30BC"},
        {U"\u30BD", U"\u30BD", U"\u30BE", U"\u30BE"},
        {U"\u30BF", U"\u30BF", U"\u30C0", U"\u30C0"},
        {U"\u30C1", U"\u30C1", U"\u30C2", U"\u30C2"},
        {U"\u30C4", U"\u30C4", U"\u30C5", U"\u30C5"},
        {U"\u30C3", U"\u30C3", U"_", U"_"},
        {U"\u30C6", U"\u30C6", U"\u30C7", U"\u30C7"},
        {U"\u30C8", U"\u30C8", U"\u30C9", U"\u30C9"},
        {U"\u30F0", U"\u30F0", U"_", U"_"},
        {U"\\", U"\\"},
        {U"\u30CA", U"\u30CA", U"\u30D0", U"\u30D0"},
        {U"\u30CB", U"\u30CB", U"\u30D3", U"\u30D3"},
        {U"\u30CC", U"\u30CC", U"\u30D6", U"\u30D6"},
        {U"\u30CD", U"\u30CD", U"\u30D9", U"\u30D9"},
        {U"\u30CE", U"\u30CE", U"\u30DC", U"\u30DC"},
        {U"\u30CF", U"\u30CF", U"\u30D1", U"\u30D1"},
        {U"\u30D2", U"\u30D2", U"\u30D4", U"\u30D4"},
        {U"\u30D5", U"\u30D5", U"\u30D7", U"\u30D7"},
        {U"\u30D8", U"\u30D8", U"\u30DA", U"\u30DA"},
        {U"\u30DB", U"\u30DB", U"\u30DD", U"\u30DD"},
        {U"\u30F1", U"\u30F1", U"_", U"_"},
        {U"\u30DE", U"\u30DE", U"\u30E9", U"\u30E9"},
        {U"\u30DF", U"\u30DF", U"\u30EA", U"\u30EA"},
        {U"\u30E0", U"\u30E0", U"\u30EB", U"\u30EB"},
        {U"\u30E1", U"\u30E1", U"\u30EC", U"\u30EC"},
        {U"\u30E2", U"\u30E2", U"\u30ED", U"\u30ED"},
        {U"\u30E4", U"\u30E4", U"\u30E3", U"\u30E3"},
        {U"\u30E6", U"\u30E6", U"\u30E5", U"\u30E5"},
        {U"\u30E8", U"\u30E8", U"\u30E7", U"\u30E7"},
        {U"\u30EF", U"\u30EF", U"\u30EE", U"\u30EE"},
        {U"\u30F2", U"\u30F2", U"_", U"_"},
        {U" ", U" "},
};

inline constexpr SoftKeyEntry kPunctuation[] = {
        {U"\u3002", U"\u3002"},
        {U"\uFF0C", U"\uFF0C"},
        {U"\u3001", U"\u3001"},
        {U"\uFF1B", U"\uFF1B"},
        {U"\uFF1A", U"\uFF1A"},
        {U"\uFF1F", U"\uFF1F"},
        {U"\uFF01", U"\uFF01"},
        {U"\u2026", U"\u2026\u2026"},
        {U"\u2014", U"\u2014\u2014"},
        {U".", U"."},
        {U"-", U"-"},
        {U"\u2025", U"\u2025"},
        {U"=", U"="},
        {U"\u2018", U"\u2018"},
        {U"\u2019", U"\u2019"},
        {U"\u201C", U"\u201C"},
        {U"\u201D", U"\u201D"},
        {U"\u3005", U"\u3005"},
        {U"\uFF5E", U"\uFF5E"},
        {U"\u2016", U"\u2016"},
        {U"\uFF1A", U"\uFF1A"},
        {U"\uFF02", U"\uFF02"},
        {U"\uFF07", U"\uFF07"},
        {U"\u3001", U"\u3001"},
        {U"|", U"|"},
        {U"\uFF02", U"\uFF02"},
        {U"\u3014", U"\u3014"},
        {U"\u3015", U"\u3015"},
        {U"<", U"<"},
        {U">", U">"},
        {U"\u300A", U"\u300A"},
        {U"\u300B", U"\u300B"},
        {U"\u300C", U"\u300C"},
        {U"\u300D", U"\u300D"},
        {U"\u300E", U"\u300E"},
        {U"\u300F", U"\u300F"},
        {U".", U"."},
        {U"\u300C", U"\u300C"},
        {U"\u300D", U"\u300D"},
        {U"\u3010", U"\u3010"},
        {U"\u3011", U"\u3011"},
        {U"\uFF08", U"\uFF08"},
        {U"\uFF09", U"\uFF09"},
        {U"[", U"["},
        {U"]", U"]"},
        {U"{", U"{"},
        {U"}", U"}"},
        {U" ", U" "},
};

inline constexpr SoftKeyEntry kNumerals[] = {
        {U"\u2160", U"\u2160"},
        {U"\u2161", U"\u2161"},
        {U"\u2162", U"\u2162"},
        {U"\u2163", U"\u2163"},
        {U"\u2164", U"\u2164"},
        {U"\u2165", U"\u2165"},
        {U"\u2166", U"\u2166"},
        {U"\u2167", U"\u2167"},
        {U"\u2168", U"\u2168"},
        {U"\u2169", U"\u2169"},
        {U"\u216A", U"\u216A"},
        {U"\u216B", U"\u216B"},
        {U"=", U"="},
        {U"1.", U"1.", U"11.", U"11."},
        {U"2.", U"2.", U"12.", U"12."},
        {U"3.", U"3.", U"13.", U"13."},
        {U"4.", U"4.", U"14.", U"14."},
        {U"5.", U"5.", U"15.", U"15."},
        {U"6.", U"6.", U"16.", U"16."},
        {U"7.", U"7.", U"17.", U"17."},
        {U"8.", U"8.", U"18.", U"18."},
        {U"9.", U"9.", U"19.", U"19."},
        {U"10.", U"10.", U"20.", U"20."},
        {U"[", U"["},
        {U"]", U"]"},
        {U"\\", U"\\"},
        {U"(\u4E00)", U"(\u4E00)", U"\u2460", U"\u2460"},
        {U"(\u4E8C)", U"(\u4E8C)", U"\u2461", U"\u2461"},
        {U"(\u4E09)", U"(\u4E09)", U"\u2462", U"\u2462"},
        {U"(\u56DB)", U"(\u56DB)", U"\u2463", U"\u2463"},
        {U"(\u4E94)", U"(\u4E94)", U"\u2464", U"\u2464"},
        {U"(\u516D)", U"(\u516D)", U"\u2465", U"\u2465"},
        {U"(\u4E03)", U"(\u4E03)", U"\u2466", U"\u2466"},
        {U"(\u516B)", U"(\u516B)", U"\u2467", U"\u2467"},
        {U"(\u4E5D)", U"(\u4E5D)", U"\u2468", U"\u2468"},
        {U"(\u5341)", U"(\u5341)", U"\u2469", U"\u2469"},
        {U"'", U"'"},
        {U"(1)", U"(1)", U"\u2474", U"\u2474"},
        {U"(2)", U"(2)", U"\u2475", U"\u2475"},
        {U"(3)", U"(3)", U"\u2476", U"\u2476"},
        {U"(4)", U"(4)", U"\u2477", U"\u2477"},
        {U"(5)", U"(5)", U"\u2478", U"\u2478"},
        {U"(6)", U"(6)", U"\u2479", U"\u2479"},
        {U"(7)", U"(7)", U"\u247A", U"\u247A"},
        {U"(8)", U"(8)", U"\u247B", U"\u247B"},
        {U"(9)", U"(9)", U"\u247C", U"\u247C"},
        {U"(10)", U"(10)", U"\u247D", U"\u247D"},
        {U" ", U" "},
};

inline constexpr SoftKeyEntry kMath[] = {
        {U"\u2248", U"\u2248"},
        {U"\u2261", U"\u2261"},
        {U"\u2260", U"\u2260"},
        {U"=", U"="},
        {U"\u2264", U"\u2264"},
        {U"\u2265", U"\u2265"},
        {U"<", U"<"},
        {U">", U">"},
        {U"\u226E", U"\u226E"},
        {U"\u226F", U"\u226F"},
        {U"0", U"0"},
        {U"-", U"-"},
        {U"=", U"="},
        {U"\u00B1", U"\u00B1"},
        {U"+", U"+"},
        {U"\u2212", U"\u2212"},
        {U"\u00D7", U"\u00D7"},
        {U"\u00F7", U"\u00F7"},
        {U"\uFF0F", U"\uFF0F"},
        {U"u", U"u"},
        {U"\u222B", U"\u222B"},
        {U"\u222E", U"\u222E"},
        {U"\u221D", U"\u221D"},
        {U"\u221E", U"\u221E"},
        {U"]", U"]"},
        {U"\\", U"\\"},
        {U"\u2227", U"\u2227"},
        {U"\u2228", U"\u2228"},
        {U"\u03A3", U"\u03A3"},
        {U"\u03A0", U"\u03A0"},
        {U"\u222A", U"\u222A"},
        {U"\u2229", U"\u2229"},
        {U"\u2208", U"\u2208"},
        {U"k", U"k"},
        {U"\u2234", U"\u2234"},
        {U"\u2235", U"\u2235"},
        {U"'", U"'"},
        {U"\u22A5", U"\u22A5"},
        {U"\u2225", U"\u2225"},
        {U"\u2220", U"\u2220"},
        {U"\u2312", U"\u2312"},
        {U"\u2299", U"\u2299"},
        {U"\u224C", U"\u224C"},
        {U"\u223D", U"\u223D"},
        {U",", U","},
        {U"\u221A", U"\u221A"},
        {U"/", U"/"},
        {U" ", U" "},
};

inline constexpr SoftKeyEntry kBoxDrawing[] = {
        {U"\u250C", U"\u250C"},
        {U"\u250D", U"\u250D"},
        {U"\u250E", U"\u250E"},
        {U"\u250F", U"\u250F"},
        {U"\u2510", U"\u2510"},
        {U"\u2511", U"\u2511"},
        {U"\u2512", U"\u2512"},
        {U"\u2513", U"\u2513"},
        {U"8", U"8"},
        {U"\u2500", U"\u2500", U"\u2501", U"\u2501"},
        {U"\u2504", U"\u2504", U"\u2505", U"\u2505"},
        {U"\u2508", U"\u2508", U"\u2509", U"\u2509"},
        {U"=", U"="},
        {U"\u251C", U"\u251C"},
        {U"\u251D", U"\u251D"},
        {U"\u251E", U"\u251E"},
        {U"\u251F", U"\u251F"},
        {U"\u2520", U"\u2520"},
        {U"\u2521", U"\u2521"},
        {U"\u2524", U"\u2524"},
        {U"\u2525", U"\u2525"},
        {U"\u2526", U"\u2526"},
        {U"\u2502", U"\u2502", U"\u2503", U"\u2503"},
        {U"\u2506", U"\u2506", U"\u2507", U"\u2507"},
        {U"\u250A", U"\u250A", U"\u250B", U"\u250B"},
        {U"\\", U"\\"},
        {U"\u2534", U"\u2534"},
        {U"\u2535", U"\u2535"},
        {U"\u2536", U"\u2536"},
        {U"\u2537", U"\u2537"},
        {U"\u2538", U"\u2538"},
        {U"\u252C", U"\u252C"},
        {U"\u252D", U"\u252D"},
        {U"\u252E", U"\u252E"},
        {U"\u252F", U"\u252F"},
        {U";", U";"},
        {U"'", U"'"},
        {U"\u253C", U"\u253C"},
        {U"\u253D", U"\u253D"},
        {U"\u253E", U"\u253E"},
        {U"\u253F", U"\u253F"},
        {U"\u2540", U"\u2540"},
        {U"\u2541", U"\u2541"},
        {U"\u2542", U"\u2542"},
        {U"\u2543", U"\u2543"},
        {U".", U"."},
        {U"/", U"/"},
        {U" ", U" "},
};

inline constexpr SoftKeyEntry kChineseNum[] = {
        {U"`", U"`"},
        {U"\u4E00", U"\u4E00", U"\u58F9", U"\u58F9"},
        {U"\u4E8C", U"\u4E8C", U"\u8D30", U"\u8D30"},
        {U"\u4E09", U"\u4E09", U"\u53C1", U"\u53C1"},
        {U"\u56DB", U"\u56DB", U"\u8086", U"\u8086"},
        {U"\u4E94", U"\u4E94", U"\u4F0D", U"\u4F0D"},
        {U"\u516D", U"\u516D", U"\u9646", U"\u9646"},
        {U"\u4E03", U"\u4E03", U"\u67D2", U"\u67D2"},
        {U"\u516B", U"\u516B", U"\u634C", U"\u634C"},
        {U"\u4E5D", U"\u4E5D", U"\u7396", U"\u7396"},
        {U"\u25CB", U"\u25CB", U"\u96F6", U"\u96F6"},
        {U"-", U"-"},
        {U"=", U"="},
        {U"\u5343", U"\u5343", U"\u4EDF", U"\u4EDF"},
        {U"\u4E07", U"\u4E07", U"\u5FAE", U"\u5FAE"},
        {U"e", U"e"},
        {U"r", U"r"},
        {U"\u592A", U"\u592A"},
        {U"\u4EBF", U"\u4EBF"},
        {U"u", U"u"},
        {U"i", U"i"},
        {U"o", U"o"},
        {U"\u62CD", U"\u62CD", U"\u76AE", U"\u76AE"},
        {U"[", U"["},
        {U"]", U"]"},
        {U"\\", U"\\"},
        {U"\u827E", U"\u827E", U"\u963F", U"\u963F"},
        {U"\u5341", U"\u5341", U"\u62FE", U"\u62FE"},
        {U"d", U"d"},
        {U"\u5206", U"\u5206", U"\u98DE", U"\u98DE"},
        {U"g", U"g"},
        {U"\u6BEB", U"\u6BEB"},
        {U"\u5409", U"\u5409"},
        {U"k", U"k"},
        {U"\u5398", U"\u5398"},
        {U";", U";"},
        {U"'", U"'"},
        {U"\u5146", U"\u5146"},
        {U"x", U"x"},
        {U"c", U"c"},
        {U"v", U"v"},
        {U"\u767E", U"\u767E", U"\u4F70", U"\u4F70"},
        {U"\u7EB3", U"\u7EB3"},
        {U"m", U"m"},
        {U",", U","},
        {U".", U"."},
        {U"/", U"/"},
        {U" ", U" "},
};

inline constexpr SoftKeyEntry kSpecial[] = {
        {U"`", U"`"},
        {U"1", U"1"},
        {U"2", U"2"},
        {U"3", U"3"},
        {U"4", U"4"},
        {U"5", U"5"},
        {U"6", U"6"},
        {U"7", U"7"},
        {U"8", U"8"},
        {U"9", U"9"},
        {U"0", U"0"},
        {U"-", U"-"},
        {U"=", U"="},
        {U"\u00A7", U"\u00A7"},
        {U"\u2116", U"\u2116"},
        {U"\u2606", U"\u2606"},
        {U"\u2605", U"\u2605"},
        {U"\u25CB", U"\u25CB"},
        {U"\u25CF", U"\u25CF"},
        {U"\u25CE", U"\u25CE"},
        {U"\u25C7", U"\u25C7"},
        {U"\u25C6", U"\u25C6"},
        {U"\u25A1", U"\u25A1"},
        {U"\u2103", U"\u2103"},
        {U"\u2030", U"\u2030"},
        {U"\u20AC", U"\u20AC"},
        {U"\u25A0", U"\u25A0"},
        {U"\u25B3", U"\u25B3"},
        {U"\u25B2", U"\u25B2"},
        {U"\u203B", U"\u203B"},
        {U"\u2192", U"\u2192"},
        {U"\u2190", U"\u2190"},
        {U"\u2191", U"\u2191"},
        {U"\u2193", U"\u2193"},
        {U"=", U"="},
        {U"\u00A4", U"\u00A4"},
        {U"\u00B0", U"\u00B0"},
        {U"#", U"#"},
        {U"&", U"&"},
        {U"@", U"@"},
        {U"\uFF3C", U"\uFF3C"},
        {U"\u2227", U"\u2227"},
        {U"\uFF3F", U"\uFF3F"},
        {U"\uFF0D", U"\uFF0D"},
        {U"\u2014", U"\u2014"},
        {U"\u2642", U"\u2642"},
        {U"\u2640", U"\u2640"},
        {U" ", U" "},
};

inline constexpr SoftKeyEntry kIpa[] = {
        {U"p", U"p"},
        {U"b", U"b"},
        {U"t", U"t"},
        {U"d", U"d"},
        {U"\u0288", U"\u0288"},
        {U"\u0256", U"\u0256"},
        {U"c", U"c"},
        {U"\u025F", U"\u025F"},
        {U"k", U"k"},
        {U"\u0261", U"\u0261"},
        {U"q", U"q"},
        {U"\u0262", U"\u0262"},
        {U"\u0294", U"\u0294"},
        {U"m", U"m"},
        {U"\u0271", U"\u0271"},
        {U"n", U"n"},
        {U"\u0273", U"\u0273"},
        {U"\u0272", U"\u0272"},
        {U"\u014B", U"\u014B"},
        {U"\u0274", U"\u0274"},
        {U"r", U"r"},
        {U"\u0280", U"\u0280"},
        {U"\u027E", U"\u027E"},
        {U"l", U"l"},
        {U"\u026D", U"\u026D"},
        {U"\u028E", U"\u028E"},
        {U"\u0278", U"\u0278"},
        {U"\u03B2", U"\u03B2"},
        {U"f", U"f"},
        {U"v", U"v"},
        {U"\u03B8", U"\u03B8"},
        {U"\u00F0", U"\u00F0"},
        {U"s", U"s"},
        {U"z", U"z"},
        {U"\u0283", U"\u0283"},
        {U"\u0292", U"\u0292"},
        {U"h", U"h"},
        {U"i", U"i"},
        {U"y", U"y"},
        {U"\u026A", U"\u026A"},
        {U"e", U"e"},
        {U"\u00F8", U"\u00F8"},
        {U"\u025B", U"\u025B"},
        {U"\u00E6", U"\u00E6"},
        {U"a", U"a"},
        {U"\u0251", U"\u0251"},
        {U"\u0252", U"\u0252"},
        {U" ", U" "},
};

inline constexpr SoftKeyEntry kCards[] = {
        {U"\U0001F0A1", U"\U0001F0A1"},
        {U"\U0001F0A2", U"\U0001F0A2"},
        {U"\U0001F0A3", U"\U0001F0A3"},
        {U"\U0001F0A4", U"\U0001F0A4"},
        {U"\U0001F0A5", U"\U0001F0A5"},
        {U"\U0001F0A6", U"\U0001F0A6"},
        {U"\U0001F0A7", U"\U0001F0A7"},
        {U"\U0001F0A8", U"\U0001F0A8"},
        {U"\U0001F0A9", U"\U0001F0A9"},
        {U"\U0001F0AA", U"\U0001F0AA"},
        {U"\U0001F0AB", U"\U0001F0AB"},
        {U"\U0001F0AD", U"\U0001F0AD"},
        {U"\U0001F0AE", U"\U0001F0AE"},
        {U"\U0001F0B1", U"\U0001F0B1"},
        {U"\U0001F0B2", U"\U0001F0B2"},
        {U"\U0001F0B3", U"\U0001F0B3"},
        {U"\U0001F0B4", U"\U0001F0B4"},
        {U"\U0001F0B5", U"\U0001F0B5"},
        {U"\U0001F0B6", U"\U0001F0B6"},
        {U"\U0001F0B7", U"\U0001F0B7"},
        {U"\U0001F0B8", U"\U0001F0B8"},
        {U"\U0001F0B9", U"\U0001F0B9"},
        {U"\U0001F0BA", U"\U0001F0BA"},
        {U"\U0001F0BB", U"\U0001F0BB"},
        {U"\U0001F0BD", U"\U0001F0BD"},
        {U"\U0001F0BE", U"\U0001F0BE"},
        {U"\U0001F0C1", U"\U0001F0C1"},
        {U"\U0001F0C2", U"\U0001F0C2"},
        {U"\U0001F0C3", U"\U0001F0C3"},
        {U"\U0001F0C4", U"\U0001F0C4"},
        {U"\U0001F0C5", U"\U0001F0C5"},
        {U"\U0001F0C6", U"\U0001F0C6"},
        {U"\U0001F0C7", U"\U0001F0C7"},
        {U"\U0001F0C8", U"\U0001F0C8"},
        {U"\U0001F0C9", U"\U0001F0C9"},
        {U"\U0001F0CA", U"\U0001F0CA"},
        {U"\U0001F0CB", U"\U0001F0CB"},
        {U"\U0001F0D1", U"\U0001F0D1"},
        {U"\U0001F0D2", U"\U0001F0D2"},
        {U"\U0001F0D3", U"\U0001F0D3"},
        {U"\U0001F0D4", U"\U0001F0D4"},
        {U"\U0001F0D5", U"\U0001F0D5"},
        {U"\U0001F0D6", U"\U0001F0D6"},
        {U"\U0001F0D7", U"\U0001F0D7"},
        {U"\U0001F0D8", U"\U0001F0D8"},
        {U"\U0001F0D9", U"\U0001F0D9"},
        {U"\U0001F0DA", U"\U0001F0DA"},
        {U" ", U" "},
};

inline constexpr SoftKeyEntry kMahjong[] = {
        {U"\U0001F000", U"\U0001F000"},
        {U"\U0001F001", U"\U0001F001"},
        {U"\U0001F002", U"\U0001F002"},
        {U"\U0001F003", U"\U0001F003"},
        {U"\U0001F004", U"\U0001F004"},
        {U"\U0001F005", U"\U0001F005"},
        {U"\U0001F006", U"\U0001F006"},
        {U"\U0001F007", U"\U0001F007"},
        {U"\U0001F008", U"\U0001F008"},
        {U"\U0001F009", U"\U0001F009"},
        {U"\U0001F00A", U"\U0001F00A"},
        {U"\U0001F00B", U"\U0001F00B"},
        {U"\U0001F00C", U"\U0001F00C"},
        {U"\U0001F00D", U"\U0001F00D"},
        {U"\U0001F00E", U"\U0001F00E"},
        {U"\U0001F00F", U"\U0001F00F"},
        {U"\U0001F010", U"\U0001F010"},
        {U"\U0001F011", U"\U0001F011"},
        {U"\U0001F012", U"\U0001F012"},
        {U"\U0001F013", U"\U0001F013"},
        {U"\U0001F014", U"\U0001F014"},
        {U"\U0001F015", U"\U0001F015"},
        {U"\U0001F016", U"\U0001F016"},
        {U"\U0001F017", U"\U0001F017"},
        {U"\U0001F018", U"\U0001F018"},
        {U"\U0001F019", U"\U0001F019"},
        {U"\U0001F01A", U"\U0001F01A"},
        {U"\U0001F01B", U"\U0001F01B"},
        {U"\U0001F01C", U"\U0001F01C"},
        {U"\U0001F01D", U"\U0001F01D"},
        {U"\U0001F01E", U"\U0001F01E"},
        {U"\U0001F01F", U"\U0001F01F"},
        {U"\U0001F020", U"\U0001F020"},
        {U"\U0001F021", U"\U0001F021"},
        {U"\U0001F022", U"\U0001F022"},
        {U"\U0001F023", U"\U0001F023"},
        {U"\U0001F024", U"\U0001F024"},
        {U"\U0001F025", U"\U0001F025"},
        {U"\U0001F026", U"\U0001F026"},
        {U"\U0001F027", U"\U0001F027"},
        {U"\U0001F028", U"\U0001F028"},
        {U"\U0001F029", U"\U0001F029"},
        {U"\U0001F02A", U"\U0001F02A"},
        {U"\U0001F02B", U"\U0001F02B"},
        {U",", U","},
        {U".", U"."},
        {U"/", U"/"},
        {U" ", U" "},
};

inline constexpr SoftKeyEntry kMusic[] = {
        {U"\U0001D100", U"\U0001D100"},
        {U"\U0001D101", U"\U0001D101"},
        {U"\U0001D102", U"\U0001D102"},
        {U"\U0001D103", U"\U0001D103"},
        {U"\U0001D104", U"\U0001D104"},
        {U"\U0001D105", U"\U0001D105"},
        {U"\U0001D106", U"\U0001D106"},
        {U"\U0001D107", U"\U0001D107"},
        {U"\U0001D108", U"\U0001D108"},
        {U"\U0001D109", U"\U0001D109"},
        {U"\U0001D10A", U"\U0001D10A"},
        {U"\U0001D10B", U"\U0001D10B"},
        {U"\U0001D10C", U"\U0001D10C"},
        {U"\U0001D10D", U"\U0001D10D"},
        {U"\U0001D10E", U"\U0001D10E"},
        {U"\U0001D10F", U"\U0001D10F"},
        {U"\U0001D110", U"\U0001D110"},
        {U"\U0001D111", U"\U0001D111"},
        {U"\U0001D112", U"\U0001D112"},
        {U"\U0001D113", U"\U0001D113"},
        {U"\U0001D114", U"\U0001D114"},
        {U"\U0001D115", U"\U0001D115"},
        {U"\U0001D116", U"\U0001D116"},
        {U"\U0001D117", U"\U0001D117"},
        {U"\U0001D118", U"\U0001D118"},
        {U"\U0001D119", U"\U0001D119"},
        {U"\U0001D11A", U"\U0001D11A"},
        {U"\U0001D11B", U"\U0001D11B"},
        {U"\U0001D11C", U"\U0001D11C"},
        {U"\U0001D11D", U"\U0001D11D"},
        {U"\U0001D11E", U"\U0001D11E"},
        {U"\U0001D11F", U"\U0001D11F"},
        {U"\U0001D120", U"\U0001D120"},
        {U"\U0001D121", U"\U0001D121"},
        {U"\U0001D122", U"\U0001D122"},
        {U"\U0001D123", U"\U0001D123"},
        {U"\U0001D124", U"\U0001D124"},
        {U"\U0001D125", U"\U0001D125"},
        {U"\U0001D126", U"\U0001D126"},
        {U"\U0001D129", U"\U0001D129"},
        {U"\U0001D12A", U"\U0001D12A"},
        {U"\U0001D12B", U"\U0001D12B"},
        {U"\U0001D12C", U"\U0001D12C"},
        {U"\U0001D12D", U"\U0001D12D"},
        {U"\U0001D12E", U"\U0001D12E"},
        {U"\U0001D12F", U"\U0001D12F"},
        {U"\U0001D130", U"\U0001D130"},
        {U" ", U" "},
};

inline constexpr SoftKeyEntry kUnits[] = {
        {U"\u3373", U"\u3373"},
        {U"\u3376", U"\u3376"},
        {U"\u3377", U"\u3377"},
        {U"\u3399", U"\u3399"},
        {U"\u339A", U"\u339A"},
        {U"\u339B", U"\u339B"},
        {U"\u339C", U"\u339C"},
        {U"\u339D", U"\u339D"},
        {U"\u339E", U"\u339E"},
        {U"\u33CC", U"\u33CC"},
        {U"\u3378", U"\u3378"},
        {U"\u339F", U"\u339F"},
        {U"\u33A0", U"\u33A0"},
        {U"\u33A1", U"\u33A1"},
        {U"\u33A2", U"\u33A2"},
        {U"\u33CA", U"\u33CA"},
        {U"\u33FF", U"\u33FF"},
        {U"\u3379", U"\u3379"},
        {U"\u3395", U"\u3395"},
        {U"\u3396", U"\u3396"},
        {U"\u3397", U"\u3397"},
        {U"\u3398", U"\u3398"},
        {U"\u33A3", U"\u33A3"},
        {U"\u33A4", U"\u33A4"},
        {U"\u33A5", U"\u33A5"},
        {U"\u33A6", U"\u33A6"},
        {U"\u33C4", U"\u33C4"},
        {U"\u33A7", U"\u33A7"},
        {U"\u33AE", U"\u33AE"},
        {U"\u33A8", U"\u33A8"},
        {U"\u33AF", U"\u33AF"},
        {U"\u2126", U"\u2126"},
        {U"\u33C0", U"\u33C0"},
        {U"\u33C1", U"\u33C1"},
        {U"\u33B4", U"\u33B4"},
        {U"\u33B5", U"\u33B5"},
        {U"\u33B6", U"\u33B6"},
        {U"\u33B7", U"\u33B7"},
        {U"\u33B8", U"\u33B8"},
        {U"\u33B9", U"\u33B9"},
        {U"\u33DE", U"\u33DE"},
        {U"\u3380", U"\u3380"},
        {U"\u3381", U"\u3381"},
        {U"\u3382", U"\u3382"},
        {U"\u3383", U"\u3383"},
        {U"\u3384", U"\u3384"},
        {U"\u33DF", U"\u33DF"},
        {U" ", U" "},
};

inline constexpr SoftKeyEntry kCurrency[] = {
        {U"`", U"`"},
        {U"1", U"1"},
        {U"2", U"2"},
        {U"3", U"3"},
        {U"4", U"4"},
        {U"5", U"5"},
        {U"6", U"6"},
        {U"7", U"7"},
        {U"8", U"8"},
        {U"9", U"9"},
        {U"0", U"0"},
        {U"-", U"-"},
        {U"=", U"="},
        {U"$", U"$"},
        {U"\u20AC", U"\u20AC"},
        {U"\u0192", U"\u0192"},
        {U"\u00A3", U"\u00A3"},
        {U"\u20A4", U"\u20A4"},
        {U"\u00A5", U"\u00A5"},
        {U"\u20B5", U"\u20B5"},
        {U"\u00A2", U"\u00A2"},
        {U"\u0E3F", U"\u0E3F"},
        {U"\u20AE", U"\u20AE"},
        {U"\u09F2", U"\u09F2"},
        {U"\u09F3", U"\u09F3"},
        {U"\u0BF9", U"\u0BF9"},
        {U"\u17DB", U"\u17DB"},
        {U"\u20A0", U"\u20A0"},
        {U"\u20A1", U"\u20A1"},
        {U"\u20A2", U"\u20A2"},
        {U"\u20A3", U"\u20A3"},
        {U"\u20A5", U"\u20A5"},
        {U"\u20A6", U"\u20A6"},
        {U"\u20A7", U"\u20A7"},
        {U"\u20A8", U"\u20A8"},
        {U"\u20A9", U"\u20A9"},
        {U"\u20AA", U"\u20AA"},
        {U"\u20AB", U"\u20AB"},
        {U"\u20AD", U"\u20AD"},
        {U"\u20AF", U"\u20AF"},
        {U"\u20B0", U"\u20B0"},
        {U"\u20B1", U"\u20B1"},
        {U"\u20B2", U"\u20B2"},
        {U"\u20B3", U"\u20B3"},
        {U"\u20B4", U"\u20B4"},
        {U"\uFDFC", U"\uFDFC"},
        {U"\u00A4", U"\u00A4"},
        {U" ", U" "},
};

inline constexpr SoftKeyEntry kSuperSub[] = {
        {U"\u207F", U"\u207F"},
        {U"\u2071", U"\u2071"},
        {U"\u2070", U"\u2070"},
        {U"\u00B9", U"\u00B9"},
        {U"\u00B2", U"\u00B2"},
        {U"\u00B3", U"\u00B3"},
        {U"\u2074", U"\u2074"},
        {U"\u2075", U"\u2075"},
        {U"\u2076", U"\u2076"},
        {U"\u2077", U"\u2077"},
        {U"\u2078", U"\u2078"},
        {U"\u2079", U"\u2079"},
        {U"\u207A", U"\u207A"},
        {U"\u207B", U"\u207B"},
        {U"\u207C", U"\u207C"},
        {U"\u208A", U"\u208A"},
        {U"\u208B", U"\u208B"},
        {U"t", U"t"},
        {U"y", U"y"},
        {U"u", U"u"},
        {U"i", U"i"},
        {U"o", U"o"},
        {U"p", U"p"},
        {U"[", U"["},
        {U"]", U"]"},
        {U"\\", U"\\"},
        {U"\u208C", U"\u208C"},
        {U"\u207D", U"\u207D"},
        {U"\u207E", U"\u207E"},
        {U"\u208D", U"\u208D"},
        {U"\u208E", U"\u208E"},
        {U"\u2080", U"\u2080"},
        {U"\u2081", U"\u2081"},
        {U"\u2082", U"\u2082"},
        {U"\u2083", U"\u2083"},
        {U"\u2084", U"\u2084"},
        {U"\u2085", U"\u2085"},
        {U"\u2086", U"\u2086"},
        {U"\u2087", U"\u2087"},
        {U"\u2088", U"\u2088"},
        {U"\u2089", U"\u2089"},
        {U"\u2090", U"\u2090"},
        {U"\u2091", U"\u2091"},
        {U"\u2092", U"\u2092"},
        {U"\u2093", U"\u2093"},
        {U"\u2094", U"\u2094"},
        {U"/", U"/"},
        {U" ", U" "},
};

inline constexpr SoftKeyEntry kArrows[] = {
        {U"\u2190", U"\u2190"},
        {U"\u2191", U"\u2191"},
        {U"\u2192", U"\u2192"},
        {U"\u2193", U"\u2193"},
        {U"\u2199", U"\u2199"},
        {U"\u2198", U"\u2198"},
        {U"\u2196", U"\u2196"},
        {U"\u2197", U"\u2197"},
        {U"\u21B0", U"\u21B0"},
        {U"\u21B1", U"\u21B1"},
        {U"\u21B2", U"\u21B2"},
        {U"\u21B3", U"\u21B3"},
        {U"\u21B4", U"\u21B4"},
        {U"\u21B5", U"\u21B5"},
        {U"\u21B6", U"\u21B6"},
        {U"\u21BA", U"\u21BA"},
        {U"\u21BB", U"\u21BB"},
        {U"\u21B7", U"\u21B7"},
        {U"\u279D", U"\u279D"},
        {U"\u21C4", U"\u21C4"},
        {U"\u21C5", U"\u21C5"},
        {U"\u21C6", U"\u21C6"},
        {U"\u21C7", U"\u21C7"},
        {U"\u21C8", U"\u21C8"},
        {U"\u21C9", U"\u21C9"},
        {U"\u21CA", U"\u21CA"},
        {U"\u21CB", U"\u21CB"},
        {U"\u21CC", U"\u21CC"},
        {U"\u21CD", U"\u21CD"},
        {U"\u21CE", U"\u21CE"},
        {U"\u21CF", U"\u21CF"},
        {U"\u21D0", U"\u21D0"},
        {U"\u21D1", U"\u21D1"},
        {U"\u21D2", U"\u21D2"},
        {U"\u21D3", U"\u21D3"},
        {U"\u21D4", U"\u21D4"},
        {U"\u21D5", U"\u21D5"},
        {U"\u21D6", U"\u21D6"},
        {U"\u21D7", U"\u21D7"},
        {U"\u21D8", U"\u21D8"},
        {U"\u21D9", U"\u21D9"},
        {U"\u21DA", U"\u21DA"},
        {U"\u21DB", U"\u21DB"},
        {U"\u21AF", U"\u21AF"},
        {U"\u21B9", U"\u21B9"},
        {U"\u2194", U"\u2194"},
        {U"\u2195", U"\u2195"},
        {U" ", U" "},
};

inline constexpr SoftKeyEntry kKorean[] = {
        {U"\u3131", U"\u3131"},
        {U"\u3132", U"\u3132"},
        {U"\u3133", U"\u3133"},
        {U"\u3134", U"\u3134"},
        {U"\u3135", U"\u3135"},
        {U"\u3136", U"\u3136"},
        {U"\u3137", U"\u3137"},
        {U"\u3138", U"\u3138"},
        {U"\u3139", U"\u3139"},
        {U"\u313A", U"\u313A"},
        {U"\u313B", U"\u313B"},
        {U"\u313C", U"\u313C"},
        {U"\u313D", U"\u313D"},
        {U"\u313E", U"\u313E"},
        {U"\u313F", U"\u313F"},
        {U"\u3140", U"\u3140"},
        {U"\u3141", U"\u3141"},
        {U"\u3142", U"\u3142"},
        {U"\u3143", U"\u3143"},
        {U"\u3144", U"\u3144"},
        {U"\u3145", U"\u3145"},
        {U"\u3146", U"\u3146"},
        {U"\u3147", U"\u3147"},
        {U"\u3148", U"\u3148"},
        {U"\u3149", U"\u3149"},
        {U"\u314A", U"\u314A"},
        {U"\u314B", U"\u314B"},
        {U"\u314C", U"\u314C"},
        {U"\u314D", U"\u314D"},
        {U"\u314E", U"\u314E"},
        {U"\u314F", U"\u314F"},
        {U"\u3150", U"\u3150"},
        {U"\u3151", U"\u3151"},
        {U"\u3152", U"\u3152"},
        {U"\u3153", U"\u3153"},
        {U"\u3154", U"\u3154"},
        {U"\u3155", U"\u3155"},
        {U"\u3156", U"\u3156"},
        {U"\u3157", U"\u3157"},
        {U"\u3158", U"\u3158"},
        {U"\u3159", U"\u3159"},
        {U"\u315A", U"\u315A"},
        {U"\u315B", U"\u315B"},
        {U"\u315C", U"\u315C"},
        {U"\u315D", U"\u315D"},
        {U"\u315E", U"\u315E"},
        {U"\u315F", U"\u315F"},
        {U" ", U" "},
};

inline constexpr SoftKeyEntry kLatinSpecial[] = {
        {U"\u00E0", U"\u00E0", U"\u00C0", U"\u00C0"},
        {U"\u00E1", U"\u00E1", U"\u00C1", U"\u00C1"},
        {U"\u00E2", U"\u00E2", U"\u00C2", U"\u00C2"},
        {U"\u00E3", U"\u00E3", U"\u00C3", U"\u00C3"},
        {U"\u00E4", U"\u00E4", U"\u00C4", U"\u00C4"},
        {U"\u00E5", U"\u00E5", U"\u00C5", U"\u00C5"},
        {U"\u00E6", U"\u00E6", U"\u00C6", U"\u00C6"},
        {U"\u00E7", U"\u00E7", U"\u00C7", U"\u00C7"},
        {U"\u00E8", U"\u00E8", U"\u00C8", U"\u00C8"},
        {U"\u00E9", U"\u00E9", U"\u00C9", U"\u00C9"},
        {U"\u00EA", U"\u00EA", U"\u00CA", U"\u00CA"},
        {U"\u00EB", U"\u00EB", U"\u00CB", U"\u00CB"},
        {U"\u00EC", U"\u00EC", U"\u00CC", U"\u00CC"},
        {U"\u00ED", U"\u00ED", U"\u00CD", U"\u00CD"},
        {U"\u00EE", U"\u00EE", U"\u00CE", U"\u00CE"},
        {U"\u00EF", U"\u00EF", U"\u00CF", U"\u00CF"},
        {U"\u00F0", U"\u00F0", U"\u00D0", U"\u00D0"},
        {U"\u00F1", U"\u00F1", U"\u00D1", U"\u00D1"},
        {U"\u00F2", U"\u00F2", U"\u00D2", U"\u00D2"},
        {U"\u00F3", U"\u00F3", U"\u00D3", U"\u00D3"},
        {U"\u00F4", U"\u00F4", U"\u00D4", U"\u00D4"},
        {U"\u00F5", U"\u00F5", U"\u00D5", U"\u00D5"},
        {U"\u00F6", U"\u00F6", U"\u00D6", U"\u00D6"},
        {U"\u00F8", U"\u00F8", U"\u00D8", U"\u00D8"},
        {U"\u00F9", U"\u00F9", U"\u00D9", U"\u00D9"},
        {U"\u00FA", U"\u00FA", U"\u00DA", U"\u00DA"},
        {U"\u00FB", U"\u00FB", U"\u00DB", U"\u00DB"},
        {U"\u00FC", U"\u00FC", U"\u00DC", U"\u00DC"},
        {U"\u00FD", U"\u00FD", U"\u00DD", U"\u00DD"},
        {U"\u00FE", U"\u00FE", U"\u00DE", U"\u00DE"},
        {U"\u00DF", U"\u00DF", U"\u1E9E", U"\u1E9E"},
        {U"\u0101", U"\u0101", U"\u0100", U"\u0100"},
        {U"\u0103", U"\u0103", U"\u0102", U"\u0102"},
        {U"\u0105", U"\u0105", U"\u0104", U"\u0104"},
        {U"\u0107", U"\u0107", U"\u0106", U"\u0106"},
        {U"\u0109", U"\u0109", U"\u0108", U"\u0108"},
        {U"\u010B", U"\u010B", U"\u010A", U"\u010A"},
        {U"\u010D", U"\u010D", U"\u010C", U"\u010C"},
        {U"\u010F", U"\u010F", U"\u010E", U"\u010E"},
        {U"\u0111", U"\u0111", U"\u0110", U"\u0110"},
        {U"\u0113", U"\u0113", U"\u0112", U"\u0112"},
        {U"\u0115", U"\u0115", U"\u0114", U"\u0114"},
        {U"\u0117", U"\u0117", U"\u0116", U"\u0116"},
        {U"\u0119", U"\u0119", U"\u0118", U"\u0118"},
        {U"\u011B", U"\u011B", U"\u011A", U"\u011A"},
        {U"\u011D", U"\u011D", U"\u011C", U"\u011C"},
        {U"\u011F", U"\u011F", U"\u011E", U"\u011E"},
        {U" ", U" "},
};

inline constexpr SoftKeyEntry kRunic[] = {
        {U"\u16A0", U"\u16A0"},
        {U"\u16A1", U"\u16A1"},
        {U"\u16A2", U"\u16A2"},
        {U"\u16A3", U"\u16A3"},
        {U"\u16A4", U"\u16A4"},
        {U"\u16A5", U"\u16A5"},
        {U"\u16A6", U"\u16A6"},
        {U"\u16A7", U"\u16A7"},
        {U"\u16A8", U"\u16A8"},
        {U"\u16A9", U"\u16A9"},
        {U"\u16AA", U"\u16AA"},
        {U"\u16AB", U"\u16AB"},
        {U"\u16AC", U"\u16AC"},
        {U"\u16AD", U"\u16AD"},
        {U"\u16AE", U"\u16AE"},
        {U"\u16AF", U"\u16AF"},
        {U"\u16B0", U"\u16B0"},
        {U"\u16B1", U"\u16B1"},
        {U"\u16B2", U"\u16B2"},
        {U"\u16B3", U"\u16B3"},
        {U"\u16B4", U"\u16B4"},
        {U"\u16B5", U"\u16B5"},
        {U"\u16B6", U"\u16B6"},
        {U"\u16B7", U"\u16B7"},
        {U"\u16B8", U"\u16B8"},
        {U"\u16B9", U"\u16B9"},
        {U"\u16BA", U"\u16BA"},
        {U"\u16BB", U"\u16BB"},
        {U"\u16BC", U"\u16BC"},
        {U"\u16BD", U"\u16BD"},
        {U"\u16BE", U"\u16BE"},
        {U"\u16BF", U"\u16BF"},
        {U"\u16C0", U"\u16C0"},
        {U"\u16C1", U"\u16C1"},
        {U"\u16C2", U"\u16C2"},
        {U"\u16C3", U"\u16C3"},
        {U"\u16C4", U"\u16C4"},
        {U"\u16C5", U"\u16C5"},
        {U"\u16C6", U"\u16C6"},
        {U"\u16C7", U"\u16C7"},
        {U"\u16C8", U"\u16C8"},
        {U"\u16C9", U"\u16C9"},
        {U"\u16CA", U"\u16CA"},
        {U"\u16CB", U"\u16CB"},
        {U"\u16CC", U"\u16CC"},
        {U"\u16CD", U"\u16CD"},
        {U"\u16CE", U"\u16CE"},
        {U" ", U" "},
};

inline constexpr SoftKeyEntry kHebrew[] = {
        {U"`", U"`"},
        {U"1", U"1"},
        {U"2", U"2"},
        {U"3", U"3"},
        {U"4", U"4"},
        {U"5", U"5"},
        {U"6", U"6"},
        {U"7", U"7"},
        {U"8", U"8"},
        {U"9", U"9"},
        {U"0", U"0"},
        {U"-", U"-"},
        {U"=", U"="},
        {U"\u05D0", U"\u05D0"},
        {U"\u05D1", U"\u05D1"},
        {U"\u05D2", U"\u05D2"},
        {U"\u05D3", U"\u05D3"},
        {U"\u05D4", U"\u05D4"},
        {U"\u05D5", U"\u05D5"},
        {U"\u05D6", U"\u05D6"},
        {U"\u05D7", U"\u05D7"},
        {U"\u05D8", U"\u05D8"},
        {U"\u05D9", U"\u05D9"},
        {U"\u05DA", U"\u05DA"},
        {U"\u05DB", U"\u05DB"},
        {U"\u05DC", U"\u05DC"},
        {U"\u05DD", U"\u05DD"},
        {U"\u05DE", U"\u05DE"},
        {U"\u05DF", U"\u05DF"},
        {U"\u05E0", U"\u05E0"},
        {U"\u05E1", U"\u05E1"},
        {U"\u05E2", U"\u05E2"},
        {U"\u05E3", U"\u05E3"},
        {U"\u05E4", U"\u05E4"},
        {U"\u05E5", U"\u05E5"},
        {U"\u05E6", U"\u05E6"},
        {U"\u05E7", U"\u05E7"},
        {U"\u05E8", U"\u05E8"},
        {U"\u05E9", U"\u05E9"},
        {U"\u05EA", U"\u05EA"},
        {U"v", U"v"},
        {U"b", U"b"},
        {U"n", U"n"},
        {U"m", U"m"},
        {U",", U","},
        {U".", U"."},
        {U"/", U"/"},
        {U" ", U" "},
};

inline const SoftKeyEntry* page_entries(SoftKeyPage page, std::size_t* count) noexcept {
    switch (page) {

    case SoftKeyPage::Pc: if (count) *count = sizeof(kPc)/sizeof(kPc[0]); return kPc;
    case SoftKeyPage::Greek: if (count) *count = sizeof(kGreek)/sizeof(kGreek[0]); return kGreek;
    case SoftKeyPage::Russian: if (count) *count = sizeof(kRussian)/sizeof(kRussian[0]); return kRussian;
    case SoftKeyPage::Zhuyin: if (count) *count = sizeof(kZhuyin)/sizeof(kZhuyin[0]); return kZhuyin;
    case SoftKeyPage::Pinyin: if (count) *count = sizeof(kPinyin)/sizeof(kPinyin[0]); return kPinyin;
    case SoftKeyPage::Hira: if (count) *count = sizeof(kHira)/sizeof(kHira[0]); return kHira;
    case SoftKeyPage::Kata: if (count) *count = sizeof(kKata)/sizeof(kKata[0]); return kKata;
    case SoftKeyPage::Punctuation: if (count) *count = sizeof(kPunctuation)/sizeof(kPunctuation[0]); return kPunctuation;
    case SoftKeyPage::Numerals: if (count) *count = sizeof(kNumerals)/sizeof(kNumerals[0]); return kNumerals;
    case SoftKeyPage::Math: if (count) *count = sizeof(kMath)/sizeof(kMath[0]); return kMath;
    case SoftKeyPage::BoxDrawing: if (count) *count = sizeof(kBoxDrawing)/sizeof(kBoxDrawing[0]); return kBoxDrawing;
    case SoftKeyPage::ChineseNum: if (count) *count = sizeof(kChineseNum)/sizeof(kChineseNum[0]); return kChineseNum;
    case SoftKeyPage::Special: if (count) *count = sizeof(kSpecial)/sizeof(kSpecial[0]); return kSpecial;
    case SoftKeyPage::Ipa: if (count) *count = sizeof(kIpa)/sizeof(kIpa[0]); return kIpa;
    case SoftKeyPage::Cards: if (count) *count = sizeof(kCards)/sizeof(kCards[0]); return kCards;
    case SoftKeyPage::Mahjong: if (count) *count = sizeof(kMahjong)/sizeof(kMahjong[0]); return kMahjong;
    case SoftKeyPage::Music: if (count) *count = sizeof(kMusic)/sizeof(kMusic[0]); return kMusic;
    case SoftKeyPage::Units: if (count) *count = sizeof(kUnits)/sizeof(kUnits[0]); return kUnits;
    case SoftKeyPage::Currency: if (count) *count = sizeof(kCurrency)/sizeof(kCurrency[0]); return kCurrency;
    case SoftKeyPage::SuperSub: if (count) *count = sizeof(kSuperSub)/sizeof(kSuperSub[0]); return kSuperSub;
    case SoftKeyPage::Arrows: if (count) *count = sizeof(kArrows)/sizeof(kArrows[0]); return kArrows;
    case SoftKeyPage::Korean: if (count) *count = sizeof(kKorean)/sizeof(kKorean[0]); return kKorean;
    case SoftKeyPage::LatinSpecial: if (count) *count = sizeof(kLatinSpecial)/sizeof(kLatinSpecial[0]); return kLatinSpecial;
    case SoftKeyPage::Runic: if (count) *count = sizeof(kRunic)/sizeof(kRunic[0]); return kRunic;
    case SoftKeyPage::Hebrew: if (count) *count = sizeof(kHebrew)/sizeof(kHebrew[0]); return kHebrew;
    default: if (count) *count = 0; return nullptr;
    }
}

}  // namespace soft_keyboard_detail

inline std::size_t soft_key_count(SoftKeyPage page) noexcept {
    std::size_t n = 0;
    soft_keyboard_detail::page_entries(page, &n);
    return n;
}

inline const SoftKeyEntry* soft_key_at(SoftKeyPage page, std::size_t index) noexcept {
    std::size_t n = 0;
    const SoftKeyEntry* entries = soft_keyboard_detail::page_entries(page, &n);
    return entries != nullptr && index < n ? &entries[index] : nullptr;
}

inline int soft_key_entry_index(SoftKeyPage page, std::size_t slot) noexcept {
    using namespace soft_keyboard_detail;
    if (slot >= kSoftKeySlotCount) return -1;
    if (page == SoftKeyPage::Pc) return kPcSlotMap[slot];
    const std::size_t page_index = static_cast<std::size_t>(page);
    if (page_index >= static_cast<std::size_t>(kSoftKeyPageCount)) return -1;
    for (std::size_t i = 0; i < kPrintableSlotCount; ++i) {
        if (kPrintableSlots[i] == slot)
            return i < soft_key_count(page) ? static_cast<int>(i) : -1;
    }
    return -1;
}

}  // namespace imfw
