// RosPinyin - Simplified Chinese pinyin IME for ReactOS
// SPDX-License-Identifier: MIT
//
// M6/P9 S2: soft-keyboard symbol pages are OS-header-free data + lookup owned
// by the Win32 UI layer (A0-3 pattern). The host pins the page set, short-name
// labels and slot mapping through an explicit include path, exactly like the
// key_char table; no GDI, no <windows.h>, no IMM32 here.

#include <soft_keyboard_data.hpp>
// DEF-010: the Win32 VK -> physical-key table and the physical-key scan list
// are OS-header-free; pin them here without <windows.h> (A0-3 pattern).
#include <soft_keyboard_vk_win32.hpp>

#include <cstdio>
#include <string>

namespace {

int failures = 0;

void check(bool condition, const char* what) {
    if (!condition) {
        std::fprintf(stderr, "soft keyboard data test failed: %s\n", what);
        ++failures;
    }
}

bool u32_is(const char32_t* value, const char32_t* expected) {
    if (value == nullptr || expected == nullptr) return false;
    const std::size_t n = std::char_traits<char32_t>::length(expected);
    return std::char_traits<char32_t>::length(value) == n &&
           std::char_traits<char32_t>::compare(value, expected, n) == 0;
}

bool wide_is(const wchar_t* value, const wchar_t* expected) {
    if (value == nullptr || expected == nullptr) return false;
    const std::size_t n = std::char_traits<wchar_t>::length(expected);
    return std::char_traits<wchar_t>::length(value) == n &&
           std::char_traits<wchar_t>::compare(value, expected, n) == 0;
}

}  // namespace

int main() {
    using imfw::SoftKeyPage;

    // R23: 25 reference-A pages (flower-script page deliberately omitted);
    // R16 replaced the 1..9/A..C labels with Chinese short names.
    check(imfw::soft_key_page_count() == 25, "25 soft-keyboard pages");
    const wchar_t* expected_labels[25] = {
        L"PC", L"希腊", L"俄文", L"注音", L"拼音", L"平假", L"片假",
        L"标点", L"序号", L"数学", L"制表", L"数字", L"特殊",
        L"音标", L"纸牌", L"麻将", L"音乐", L"单位", L"货币",
        L"上下标", L"箭头", L"韩文", L"拉丁", L"卢恩", L"希伯来",
    };
    for (int i = 0; i < imfw::soft_key_page_count(); ++i) {
        check(wide_is(imfw::kSoftKeyTabLabels[i], expected_labels[i]),
              "tab label matches the Chinese short name and page position");
        check(wide_is(imfw::soft_key_tab_label(i), expected_labels[i]),
              "tab label accessor matches the table");
        check(wide_is(imfw::soft_key_page_name(static_cast<SoftKeyPage>(i)),
                      expected_labels[i]),
              "page name is the same single source as the tab label");
    }
    check(imfw::soft_key_tab_label(-1) == nullptr,
          "tab label before first is null");
    check(imfw::soft_key_tab_label(imfw::kSoftKeyPageCount) == nullptr,
          "tab label past last is null");

    // 2026-12-06 layout: 17 visible tabs + one "其他" dropdown = 18 cells
    // in exactly two rows of nine. Everything from 单位 onward is behind it.
    check(imfw::kPrimarySoftKeyPageCount == 17, "17 visible page tabs");
    check(imfw::kSoftKeyTabCellCount == 18, "18 tab cells including dropdown");
    check(imfw::kOtherTabIndex == 17, "dropdown is the 18th cell");
    for (int i = 0; i < imfw::kSoftKeyPageCount; ++i)
        check(imfw::soft_key_page_is_primary(i) == (i < 17),
              "primary/overflow split is stable");
    check(!imfw::soft_key_page_is_primary(-1) &&
              !imfw::soft_key_page_is_primary(imfw::kSoftKeyPageCount),
          "out-of-range pages are not primary");

    // 2026-12-06: space is space on EVERY key face, in both cases.
    for (int p = 0; p < imfw::soft_key_page_count(); ++p) {
        const SoftKeyPage page = static_cast<SoftKeyPage>(p);
        const std::size_t n = imfw::soft_key_count(page);
        // The PC page uses a curated slot map, so its space entry is not the
        // last array item. Locate it by its emitted text on every page.
        const imfw::SoftKeyEntry* space = nullptr;
        std::size_t space_count = 0;
        for (std::size_t i = 0; i < n; ++i) {
            if (u32_is(imfw::soft_key_at(page, i)->text, U" ")) {
                space = imfw::soft_key_at(page, i);
                ++space_count;
            }
        }
        check(space_count == 1, "exactly one space key per page");
        if (space == nullptr) continue;
        check(u32_is(space->label, U" "), "space face is blank");
        check(u32_is(space->text, U" "), "space emits exactly one space");
        check(space->alt_label == nullptr && space->alt_text == nullptr,
              "space has no shifted mapping");
        check(imfw::soft_key_entry_text(space, imfw::SoftKeyCase::Lower) == U" ",
              "lower space emits a space");
        check(imfw::soft_key_entry_text(space, imfw::SoftKeyCase::Upper) == U" ",
              "upper space emits a space");
        check(imfw::soft_key_entry_label(space, imfw::SoftKeyCase::Lower) == U" ",
              "lower space face is blank");
        check(imfw::soft_key_entry_label(space, imfw::SoftKeyCase::Upper) == U" ",
              "upper space face is blank");
    }

    // 2026-12-06: function-key names are identifiers, not case-folded text.
    for (std::size_t slot = 0; slot < imfw::kSoftKeySlotCount; ++slot) {
        if (imfw::soft_key_entry_index(SoftKeyPage::Pc, slot) >= 0) continue;
        const char32_t* label = imfw::soft_key_label(slot);
        check(label != nullptr && label[0] != U'\0',
              "function key has a printed name");
        if (label == nullptr || label[0] == U'\0') continue;
        check(label[0] >= U'A' && label[0] <= U'Z',
              "function key name starts with an upper-case letter");
    }

    for (int p = 0; p < imfw::soft_key_page_count(); ++p) {
        const SoftKeyPage page = static_cast<SoftKeyPage>(p);
        const wchar_t* name = imfw::soft_key_page_name(page);
        const wchar_t* sample = imfw::soft_key_page_sample(page);
        check(name != nullptr && name[0] != L'\0', "each page has a name");
        check(sample != nullptr && sample[0] != L'\0',
              "each page has a menu sample");
        check(imfw::soft_key_page_sample(static_cast<SoftKeyPage>(99)) == nullptr,
              "out-of-range page has no sample");
    }
    check(wide_is(imfw::soft_key_page_name(SoftKeyPage::Pc), L"PC"),
          "page 1 tab is labelled PC");
    check(wide_is(imfw::soft_key_page_sample(SoftKeyPage::Special), L"§№☆★○●"),
          "special page sample matches the reference menu");
    check(imfw::soft_key_page_name(static_cast<SoftKeyPage>(99)) == nullptr,
          "an out-of-range page has no name");

    // Every page has entries, every entry is emit-safe, and every entry is
    // placed exactly once. A blank or unreachable symbol would be a dead key.
    for (int p = 0; p < imfw::soft_key_page_count(); ++p) {
        const SoftKeyPage page = static_cast<SoftKeyPage>(p);
        const std::size_t n = imfw::soft_key_count(page);
        check(n > 0, "each page has entries");
        check(n <= imfw::soft_keyboard_detail::kPrintableSlotCount,
              "a page never needs more keys than the outline provides");
        for (std::size_t i = 0; i < n; ++i) {
            const imfw::SoftKeyEntry* entry = imfw::soft_key_at(page, i);
            check(entry != nullptr, "in-range entry exists");
            if (entry == nullptr) continue;
            check(entry->label != nullptr && entry->label[0] != U'\0',
                  "entry has a label");
            check(entry->text != nullptr && entry->text[0] != U'\0',
                  "entry has text to emit");
            check(std::char_traits<char32_t>::length(entry->text) <= 4,
                  "entry text fits the emit channel");
        }
        check(imfw::soft_key_at(page, n) == nullptr,
              "one past the last entry is null");

        bool seen[64] = {};
        std::size_t mapped = 0;
        for (std::size_t slot = 0; slot < imfw::kSoftKeySlotCount; ++slot) {
            const int index = imfw::soft_key_entry_index(page, slot);
            check(index == -1 || (index >= 0 &&
                                  static_cast<std::size_t>(index) < n),
                  "mapped entry index is in range");
            if (index < 0) continue;
            check(!seen[index], "an entry is not painted on two keys");
            seen[index] = true;
            ++mapped;
        }
        check(mapped == n, "every symbol is placed on the keyboard");
    }

    // Full QWERTY outline: 57 physical keys over five rows, each with its own
    // corner label. Painting and hit-testing both use these same slots.
    check(imfw::kSoftKeySlotCount == 57, "57 keyboard slots");
    check(imfw::kSoftKeyRowCount == 5, "five keyboard rows");
    check(imfw::soft_key_slot(imfw::kSoftKeySlotCount) == nullptr,
          "one past the last slot is null");
    check(imfw::soft_key_label(imfw::kSoftKeySlotCount) == nullptr,
          "one past the last label is null");
    for (std::size_t slot = 0; slot < imfw::kSoftKeySlotCount; ++slot) {
        const imfw::SoftKeySlot* s = imfw::soft_key_slot(slot);
        check(s != nullptr, "slot exists");
        check(imfw::soft_key_label(slot) != nullptr, "slot has a corner label");
        if (s == nullptr) continue;
        check(s->row >= 0 && s->row < imfw::kSoftKeyRowCount,
              "slot row is in range");
        check(s->x >= 0 && s->width > 0 && s->x + s->width <= 30,
              "slot stays inside the 30 half-unit keyboard");
    }
    check(u32_is(imfw::soft_key_label(0), U"`"), "slot 0 is the backtick key");

    // 2026-12-02 (owner: "',./ 按键过窄"): the five punctuation keys that
    // used to be 1 half-unit now have the same 2-unit width as a letter key.
    // 2026-12-03 owner micro-adjust: Caps 2->3, Enter 6->5; every row still
    // spans exactly 30 half-units (asserted below).
    const std::size_t punctuation_slots[] = {38, 39, 49, 50, 51};  // ; ' , . /
    for (const std::size_t slot : punctuation_slots) {
        const imfw::SoftKeySlot* s = imfw::soft_key_slot(slot);
        check(s != nullptr && s->width == 2,
              "punctuation key is as wide as a letter key");
    }
    const imfw::SoftKeySlot* caps = imfw::soft_key_slot(28);
    check(caps != nullptr && caps->width == 3,
          "Caps is wider than a letter key but shorter than two");
    const imfw::SoftKeySlot* enter = imfw::soft_key_slot(40);
    check(enter != nullptr && enter->width == 5,
          "Enter is shorter by one half-unit than the old 6-unit key");
    check(u32_is(imfw::soft_key_label(55), U""), "space bar has no short label");

    auto slot_text_is = [](SoftKeyPage page, std::size_t slot,
                           const char32_t* expected) {
        const int index = imfw::soft_key_entry_index(page, slot);
        if (index < 0) return false;
        const imfw::SoftKeyEntry* entry = imfw::soft_key_at(page, index);
        return u32_is(entry != nullptr ? entry->text : nullptr, expected);
    };
    auto has_text = [](SoftKeyPage page, const char32_t* expected) {
        for (std::size_t i = 0; i < imfw::soft_key_count(page); ++i) {
            if (u32_is(imfw::soft_key_at(page, i)->text, expected)) return true;
        }
        return false;
    };

    // One symbol from every menu page, plus the physical PC mapping.
    check(has_text(SoftKeyPage::Punctuation, U"\u3002"),
          "punctuation page has U+3002");
    check(has_text(SoftKeyPage::Greek, U"\u03B1"),
          "greek page has U+03B1");
    check(has_text(SoftKeyPage::Russian, U"\u0430"),
          "Russian page has U+0430");
    check(has_text(SoftKeyPage::Zhuyin, U"\u3105"),
          "Zhuyin page has U+3105");
    check(has_text(SoftKeyPage::Pinyin, U"\u0101"),
          "Pinyin page has U+0101");
    check(has_text(SoftKeyPage::Hira, U"\u3042"),
          "hira page has U+3042");
    check(has_text(SoftKeyPage::Kata, U"\u30A2"),
          "kata page has U+30A2");
    check(has_text(SoftKeyPage::Numerals, U"\u2160"),
          "numeral page has U+2160");
    check(has_text(SoftKeyPage::Math, U"\u00D7"),
          "math page has U+00D7");
    check(has_text(SoftKeyPage::BoxDrawing, U"\u2502"),
          "box page has the thin vertical line U+2502");
    check(has_text(SoftKeyPage::ChineseNum, U"\u4E00"),
          "Chinese numeral page has the simple form U+4E00");
    check(has_text(SoftKeyPage::Special, U"\u25B2"),
          "special page has U+25B2");

    check(slot_text_is(SoftKeyPage::Pc, 1, U"1"), "PC: 1 key emits 1");
    check(slot_text_is(SoftKeyPage::Pc, 15, U"q"), "PC: Q key emits q");
    check(slot_text_is(SoftKeyPage::Pc, 55, U" "),
          "PC: space bar emits a space");
    check(slot_text_is(SoftKeyPage::Punctuation, 0, U"\u3002"),
          "punctuation: backtick emits the Chinese full stop");
    check(slot_text_is(SoftKeyPage::Greek, 15, U"\u03B1"),
          "greek: q key emits alpha");

    // R23: reference-A upper/gray layer is data, not a case-conversion guess.
    const imfw::SoftKeyEntry* greek_q =
        imfw::soft_key_at(SoftKeyPage::Greek, 13);  // q = printable slot 13
    check(greek_q != nullptr &&
              imfw::soft_key_entry_text(greek_q, imfw::SoftKeyCase::Upper) ==
                  U"\u0391",
          "Greek q upper layer is Alpha");
    const imfw::SoftKeyEntry* chinese_one =
        imfw::soft_key_at(SoftKeyPage::ChineseNum, 1);
    check(chinese_one != nullptr &&
              imfw::soft_key_entry_text(chinese_one,
                                        imfw::SoftKeyCase::Upper) == U"\u58F9",
          "Chinese numeral 1 upper layer is 壹");
    const imfw::SoftKeyEntry* latin_sharp =
        imfw::soft_key_at(SoftKeyPage::LatinSpecial, 30);  // g = ß/ẞ
    check(latin_sharp != nullptr &&
              imfw::soft_key_entry_text(latin_sharp,
                                        imfw::SoftKeyCase::Upper) == U"\u1E9E",
          "Latin special f upper layer is capital sharp s ẞ");
    check(imfw::soft_key_entry_index(SoftKeyPage::Punctuation, 99) == -1,
          "out-of-range slot has no entry");

    // ---- R6: every displayed key is live -------------------------------
    // 48 printable slots carry a symbol on the PC page; the remaining 9 are
    // function keys carrying a virtual key code. No dead outlines.
    std::size_t printable = 0, functions = 0;
    for (std::size_t slot = 0; slot < imfw::kSoftKeySlotCount; ++slot) {
        const bool has_symbol =
            imfw::soft_key_entry_index(SoftKeyPage::Pc, slot) >= 0;
        const bool has_vk =
            imfw::soft_key_virtual_key(slot) != imfw::SoftKeyVirtualKey::None;
        check(has_symbol || has_vk, "every displayed key emits something");
        if (has_symbol) ++printable;
        if (has_vk) ++functions;
        check(!(has_symbol && has_vk), "a key never emits symbol and VK");
    }
    check(printable == 48, "48 printable PC keys");
    check(functions == 9, "9 function PC keys");

    // R15: every symbol page fills the whole printable outline. Blank key
    // outlines were the owner's "缺少符号" report; a page with fewer than 48
    // entries can never paint all the keys the user sees.
    for (int p = 0; p < imfw::soft_key_page_count(); ++p) {
        const SoftKeyPage page = static_cast<SoftKeyPage>(p);
        check(imfw::soft_key_count(page) ==
                  imfw::soft_keyboard_detail::kPrintableSlotCount,
              "each page fills all 48 printable keys");
        for (std::size_t slot = 0; slot < imfw::kSoftKeySlotCount; ++slot) {
            const int index = imfw::soft_key_entry_index(page, slot);
            const bool is_function =
                imfw::soft_key_virtual_key(slot) !=
                imfw::SoftKeyVirtualKey::None;
            check(is_function || index >= 0,
                  "every printable key has a symbol on every page");
            check(!(is_function && index >= 0),
                  "a function key never also carries a symbol");
        }
    }
    check(imfw::soft_key_virtual_key(13) == imfw::SoftKeyVirtualKey::Backspace,
          "Bksp slot sends Backspace");
    check(imfw::soft_key_virtual_key(40) == imfw::SoftKeyVirtualKey::Enter,
          "Enter slot sends Enter");
    check(imfw::soft_key_virtual_key(55) == imfw::SoftKeyVirtualKey::None,
          "space is a symbol, not a virtual key");

    // PC punctuation used to be dead outlines; now every key emits its label.
    const std::size_t pc_punct_slots[] = {0, 11, 12, 25, 26, 27, 38, 39, 49, 50, 51};
    for (const std::size_t slot : pc_punct_slots) {
        check(slot_text_is(SoftKeyPage::Pc, slot,
                           imfw::soft_key_label(slot)),
              "PC punctuation key emits its printed label");
    }

    // ---- R8: all five rows share one width -----------------------------
    for (int row = 0; row < imfw::kSoftKeyRowCount; ++row) {
        int right = 0;
        for (std::size_t slot = 0; slot < imfw::kSoftKeySlotCount; ++slot) {
            const imfw::SoftKeySlot* s = imfw::soft_key_slot(slot);
            if (s != nullptr && s->row == row) right = s->x + s->width;
        }
        check(right == imfw::kSoftKeyUnitsPerRow,
              "every row ends at the same right edge");
    }
    check(imfw::soft_key_slot(56)->x + imfw::soft_key_slot(56)->width ==
              imfw::kSoftKeyUnitsPerRow,
          "bottom row Esc reaches the common right edge");

    // ---- R9: case mapping and physical key <-> slot --------------------
    check(imfw::soft_key_case_char(U'q', imfw::SoftKeyCase::Upper) == U'Q',
          "Latin lower -> upper");
    check(imfw::soft_key_case_char(U'Q', imfw::SoftKeyCase::Lower) == U'q',
          "Latin upper -> lower");
    check(imfw::soft_key_case_char(U'\u03B1', imfw::SoftKeyCase::Upper) ==
              U'\u0391',
          "Greek alpha -> Alpha");
    check(imfw::soft_key_case_char(U'\u0430', imfw::SoftKeyCase::Upper) ==
              U'\u0410',
          "Russian a -> A");
    check(imfw::soft_key_case_char(U'\u3002', imfw::SoftKeyCase::Upper) ==
              U'\u3002',
          "punctuation has no case");
    check(u32_is(imfw::soft_key_case_text(U"abc", imfw::SoftKeyCase::Upper).c_str(),
                 U"ABC"),
          "whole text switches case");
    check(u32_is(imfw::soft_key_case_text(nullptr, imfw::SoftKeyCase::Upper).c_str(),
                 U""),
          "null text is empty after case mapping");

    for (std::size_t slot = 0; slot < imfw::kSoftKeySlotCount; ++slot) {
        const imfw::SoftKeyPhysicalKey key = imfw::soft_key_physical_at(slot);
        check(key != imfw::SoftKeyPhysicalKey::None,
              "every slot has a physical key identity");
        check(imfw::soft_key_slot_for_physical(key) == static_cast<int>(slot),
              "physical key maps back to the same slot");
    }
    check(imfw::soft_key_slot_for_physical(imfw::SoftKeyPhysicalKey::None) == -1,
          "no physical key maps to no slot");
    check(imfw::soft_key_physical_at(imfw::kSoftKeySlotCount) ==
              imfw::SoftKeyPhysicalKey::None,
          "out-of-range slot has no physical key");

    // DEF-008 regression: VK Q/A/B/C must resolve to Q/A/B/C, not to the
    // QWERTY-array entries at the A..Z offset (which emitted π/α/β/γ on the
    // Greek page). The mapping now lives in this OS-free header so the host
    // can pin all 26 letters instead of trusting a Win32-only TU.
    const imfw::SoftKeyPhysicalKey kAlphabet[26] = {
        imfw::SoftKeyPhysicalKey::A, imfw::SoftKeyPhysicalKey::B,
        imfw::SoftKeyPhysicalKey::C, imfw::SoftKeyPhysicalKey::D,
        imfw::SoftKeyPhysicalKey::E, imfw::SoftKeyPhysicalKey::F,
        imfw::SoftKeyPhysicalKey::G, imfw::SoftKeyPhysicalKey::H,
        imfw::SoftKeyPhysicalKey::I, imfw::SoftKeyPhysicalKey::J,
        imfw::SoftKeyPhysicalKey::K, imfw::SoftKeyPhysicalKey::L,
        imfw::SoftKeyPhysicalKey::M, imfw::SoftKeyPhysicalKey::N,
        imfw::SoftKeyPhysicalKey::O, imfw::SoftKeyPhysicalKey::P,
        imfw::SoftKeyPhysicalKey::Q, imfw::SoftKeyPhysicalKey::R,
        imfw::SoftKeyPhysicalKey::S, imfw::SoftKeyPhysicalKey::T,
        imfw::SoftKeyPhysicalKey::U, imfw::SoftKeyPhysicalKey::V,
        imfw::SoftKeyPhysicalKey::W, imfw::SoftKeyPhysicalKey::X,
        imfw::SoftKeyPhysicalKey::Y, imfw::SoftKeyPhysicalKey::Z,
    };
    for (int i = 0; i < 26; ++i) {
        const int vk = static_cast<int>(L'A') + i;
        check(imfw::soft_key_physical_from_ascii_upper(vk) == kAlphabet[i],
              "VK maps to the identically named physical key");
        check(imfw::soft_key_slot_for_physical(kAlphabet[i]) >= 0,
              "mapped physical key has a live slot");
    }
    check(imfw::soft_key_physical_from_ascii_upper('@') ==
              imfw::SoftKeyPhysicalKey::None,
          "non-letter has no physical key mapping");

    // DEF-010: the FULL VK -> physical-key map is now host-testable. Pin every
    // non-letter VK so a wrong constant can never silently break highlight or
    // R14 physical-key output again. Letters are pinned above.
    namespace SVK = imfw::soft_key_vk;
    struct VkCase {
        int vk;
        imfw::SoftKeyPhysicalKey want;
        const char* what;
    };
    static constexpr VkCase kVkCases[] = {
        {SVK::Back, imfw::SoftKeyPhysicalKey::Backspace, "VK_BACK"},
        {SVK::Oem3, imfw::SoftKeyPhysicalKey::Backquote, "VK_OEM_3 backquote"},
        {SVK::OemMinus, imfw::SoftKeyPhysicalKey::Minus, "VK_OEM_MINUS"},
        {SVK::OemPlus, imfw::SoftKeyPhysicalKey::Equal, "VK_OEM_PLUS"},
        {SVK::Tab, imfw::SoftKeyPhysicalKey::Tab, "VK_TAB"},
        {SVK::Oem4, imfw::SoftKeyPhysicalKey::BracketLeft, "VK_OEM_4"},
        {SVK::Oem6, imfw::SoftKeyPhysicalKey::BracketRight, "VK_OEM_6"},
        {SVK::Oem5, imfw::SoftKeyPhysicalKey::Backslash, "VK_OEM_5"},
        {SVK::Capital, imfw::SoftKeyPhysicalKey::CapsLock, "VK_CAPITAL"},
        {SVK::Oem1, imfw::SoftKeyPhysicalKey::Semicolon, "VK_OEM_1"},
        {SVK::Oem7, imfw::SoftKeyPhysicalKey::Quote, "VK_OEM_7"},
        {SVK::Return, imfw::SoftKeyPhysicalKey::Enter, "VK_RETURN"},
        {SVK::LShift, imfw::SoftKeyPhysicalKey::Shift, "VK_LSHIFT"},
        {SVK::Shift, imfw::SoftKeyPhysicalKey::Shift, "VK_SHIFT"},
        {SVK::RShift, imfw::SoftKeyPhysicalKey::RightShift, "VK_RSHIFT"},
        {SVK::OemComma, imfw::SoftKeyPhysicalKey::Comma, "VK_OEM_COMMA"},
        {SVK::OemPeriod, imfw::SoftKeyPhysicalKey::Period, "VK_OEM_PERIOD"},
        {SVK::Oem2, imfw::SoftKeyPhysicalKey::Slash, "VK_OEM_2"},
        {SVK::Insert, imfw::SoftKeyPhysicalKey::Insert, "VK_INSERT"},
        {SVK::Delete, imfw::SoftKeyPhysicalKey::Delete, "VK_DELETE"},
        {SVK::Space, imfw::SoftKeyPhysicalKey::Space, "VK_SPACE"},
        {SVK::Escape, imfw::SoftKeyPhysicalKey::Escape, "VK_ESCAPE"},
    };
    for (const VkCase& c : kVkCases) {
        check(imfw::soft_key_physical_from_vk(c.vk) == c.want,
              "VK maps to the expected physical key");
        check(imfw::soft_key_slot_for_physical(c.want) >= 0,
              "mapped physical key has a live slot");
    }
    // Digits: 0..9 VK map to Digit0..Digit9 (enum order is not numeric).
    static constexpr imfw::SoftKeyPhysicalKey kDigitKeys[10] = {
        imfw::SoftKeyPhysicalKey::Digit0, imfw::SoftKeyPhysicalKey::Digit1,
        imfw::SoftKeyPhysicalKey::Digit2, imfw::SoftKeyPhysicalKey::Digit3,
        imfw::SoftKeyPhysicalKey::Digit4, imfw::SoftKeyPhysicalKey::Digit5,
        imfw::SoftKeyPhysicalKey::Digit6, imfw::SoftKeyPhysicalKey::Digit7,
        imfw::SoftKeyPhysicalKey::Digit8, imfw::SoftKeyPhysicalKey::Digit9,
    };
    for (int d = 0; d < 10; ++d) {
        const int vk = static_cast<int>(L'0') + d;
        check(imfw::soft_key_physical_from_vk(vk) == kDigitKeys[d],
              "digit VK maps to the identically numbered physical key");
    }
    // Letters go through the same full map, not just the ASCII helper.
    for (int i = 0; i < 26; ++i) {
        const int vk = static_cast<int>(L'A') + i;
        check(imfw::soft_key_physical_from_vk(vk) == kAlphabet[i],
              "letter VK resolves through the full map");
    }
    // DEF-010 regression: ASCII 0x60 is NOT a Win32 VK for backquote. The old
    // scan list used it, so the key never highlighted; the map must reject it.
    check(SVK::Oem3 == 0xC0, "backquote VK is 0xC0 (VK_OEM_3)");
    check(imfw::soft_key_physical_from_vk(0x60) ==
              imfw::SoftKeyPhysicalKey::None,
          "ASCII 0x60 is not a mapped VK (never used as backquote again)");

    // Every VK in the authoritative scan sequence must be a live, mapped key,
    // and the backquote VK must be present in it. This cross-checks the two
    // Win32-TU lists that used to diverge.
    static_assert(imfw::kSoftKeyPhysicalScanCount == 57,
                  "57 physical keys in the scan sequence");
    bool backquote_scanned = false;
    for (std::size_t i = 0; i < imfw::kSoftKeyPhysicalScanCount; ++i) {
        const int vk = imfw::kSoftKeyPhysicalScanVks[i];
        const imfw::SoftKeyPhysicalKey physical =
            imfw::soft_key_physical_from_vk(vk);
        check(physical != imfw::SoftKeyPhysicalKey::None,
              "every scanned VK has a physical mapping");
        check(imfw::soft_key_slot_for_physical(physical) >= 0,
              "every scanned VK resolves to a live slot");
        if (vk == SVK::Oem3) backquote_scanned = true;
    }
    check(backquote_scanned, "backquote VK is in the physical scan sequence");

    // 2026-12-06: one explicit emit case per key face. Both the click path
    // (soft_key_entry_text) and the physical-key path consume this contract,
    // so a wrong page entry or a broken upper layer is caught here.
    struct PageCase {
        SoftKeyPage page;
        std::size_t slot;
        const char32_t* lower;
        const char32_t* upper;
    };
    static constexpr PageCase kPageCases[] = {
        {SoftKeyPage::Pc, 15, U"q", U"Q"},
        {SoftKeyPage::Greek, 15, U"\u03B1", U"\u0391"},
        {SoftKeyPage::Russian, 15, U"\u0430", U"\u0410"},
        {SoftKeyPage::Zhuyin, 1, U"\u3105", U"\u3105"},
        {SoftKeyPage::Pinyin, 15, U"\u0101", U"\u0101"},
        {SoftKeyPage::Hira, 0, U"\u3042", U"\u3041"},
        {SoftKeyPage::Kata, 0, U"\u30A2", U"\u30A1"},
        {SoftKeyPage::Punctuation, 0, U"\u3002", U"\u3002"},
        {SoftKeyPage::Numerals, 0, U"\u2160", U"\u2160"},
        {SoftKeyPage::Math, 0, U"\u2248", U"\u2248"},
        {SoftKeyPage::BoxDrawing, 0, U"\u250C", U"\u250C"},
        {SoftKeyPage::ChineseNum, 1, U"\u4E00", U"\u58F9"},
        {SoftKeyPage::Special, 15, U"\u00A7", U"\u00A7"},
        {SoftKeyPage::Ipa, 0, U"p", U"P"},
        {SoftKeyPage::Cards, 0, U"\U0001F0A1", U"\U0001F0A1"},
        {SoftKeyPage::Mahjong, 0, U"\U0001F000", U"\U0001F000"},
        {SoftKeyPage::Music, 0, U"\U0001D100", U"\U0001D100"},
        {SoftKeyPage::Units, 0, U"\u3373", U"\u3373"},
        {SoftKeyPage::Currency, 15, U"$", U"$"},
        {SoftKeyPage::SuperSub, 0, U"\u207F", U"\u207F"},
        {SoftKeyPage::Arrows, 0, U"\u2190", U"\u2190"},
        {SoftKeyPage::Korean, 0, U"\u3131", U"\u3131"},
        {SoftKeyPage::LatinSpecial, 0, U"\u00E0", U"\u00C0"},
        {SoftKeyPage::Runic, 0, U"\u16A0", U"\u16A0"},
        {SoftKeyPage::Hebrew, 15, U"\u05D0", U"\u05D0"},
    };
    static_assert(sizeof(kPageCases)/sizeof(kPageCases[0]) == 25,
                  "every key face has a case");
    for (const PageCase& c : kPageCases) {
        const int index = imfw::soft_key_entry_index(c.page, c.slot);
        check(index >= 0, "case slot is live on its page");
        if (index < 0) continue;
        const imfw::SoftKeyEntry* entry = imfw::soft_key_at(c.page, index);
        check(entry != nullptr, "case entry exists");
        if (entry == nullptr) continue;
        check(u32_is(imfw::soft_key_entry_text(
                         entry, imfw::SoftKeyCase::Lower).c_str(), c.lower),
              "page emits the expected lower symbol");
        check(u32_is(imfw::soft_key_entry_text(
                         entry, imfw::SoftKeyCase::Upper).c_str(), c.upper),
              "page emits the expected upper symbol");
    }

    if (failures != 0) {
        std::fprintf(stderr, "%d soft keyboard data test(s) failed\n", failures);
        return 1;
    }
    std::printf("RosPinyin soft keyboard data OK (25 pages, 13 tabs + other, 57 slots)\n");
    return 0;
}
