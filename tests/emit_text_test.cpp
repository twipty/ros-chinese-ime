// RosPinyin - Simplified Chinese pinyin IME for ReactOS
// SPDX-License-Identifier: MIT
//
// Framework gap G1 + DEF-030 regression test:
//  * the standard commit path (emit_composition_commit) emits one
//    WM_IME_COMPOSITION TRANSMESSAGE carrying GCS_RESULTSTR, the channel
//    Firefox/Chromium/GTK/SDL/AWT/Tk/Qt read through ImmGetCompositionStringW;
//  * the legacy fallback (emit_text) emits one WM_IME_CHAR per UTF-16 code
//    unit (non-BMP code points as surrogate pairs) when the IMC cannot be
//    written, so words still commit whole.
// This exact logic used to live untestable inside imm_entry.cpp and regressed
// to single-codepoint commits; it now lives in imfw-engine (imfw/emit_text.hpp).

#include <imfw/emit_text.hpp>

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string>

namespace {

int failures = 0;

void check(bool condition, const char* what) {
    if (!condition) {
        std::fprintf(stderr, "emit_text test failed: %s\n", what);
        ++failures;
    }
}

}  // namespace

int main() {
    using imfw::TransMsgSlot;

    // Empty / null inputs emit nothing.
    {
        TransMsgSlot slots[imfw::kMaxEmitMessages];
        check(imfw::emit_text(nullptr, imfw::kMaxEmitMessages, U"x") == 0,
              "null slot array emits nothing");
        check(imfw::emit_text(slots, imfw::kMaxEmitMessages, U"") == 0,
              "empty text emits nothing");
        check(imfw::emit_text(slots, 0, U"x") == 0,
              "zero capacity emits nothing");
    }

    // BMP text: one message per code point, wParam = the code unit.
    {
        TransMsgSlot slots[imfw::kMaxEmitMessages];
        const std::u32string text = U"中国";  // 0x4E2D, 0x56FD
        const std::uint32_t n =
            imfw::emit_text(slots, imfw::kMaxEmitMessages, text);
        check(n == 2, "two BMP code points emit two messages");
        check(slots[0].message == imfw::kImeCharMessage, "message is WM_IME_CHAR");
        check(slots[0].wparam == 0x4E2D && slots[1].wparam == 0x56FD,
              "wParam carries the code unit");
        check(slots[0].lparam == 0, "lParam stays zero");
    }

    // A word candidate commits whole — the exact G1 regression.
    {
        TransMsgSlot slots[imfw::kMaxEmitMessages];
        const std::u32string word = U"中华人民共和国";
        const std::uint32_t n =
            imfw::emit_text(slots, imfw::kMaxEmitMessages, word);
        check(n == word.size(), "7-character word commits all 7 units");
        for (std::uint32_t i = 0; i < n; ++i) {
            if (slots[i].message != imfw::kImeCharMessage ||
                slots[i].wparam == 0) {
                check(false, "every slot is a real WM_IME_CHAR");
                break;
            }
        }
    }

    // Non-BMP: surrogate pair, high first, low second.
    {
        TransMsgSlot slots[imfw::kMaxEmitMessages];
        // U+20BB7 (CJK Ext-B) = D842 DF B7 in UTF-16.
        const std::u32string text{U'\U00020BB7'};
        const std::uint32_t n =
            imfw::emit_text(slots, imfw::kMaxEmitMessages, text);
        check(n == 2, "non-BMP code point emits a surrogate pair");
        check(slots[0].wparam == 0xD842 && slots[1].wparam == 0xDFB7,
              "surrogate pair is high-then-low with correct values");
        check(slots[0].message == imfw::kImeCharMessage &&
                  slots[1].message == imfw::kImeCharMessage,
              "both halves are WM_IME_CHAR");
    }

    // Capacity: truncation never leaves a dangling half surrogate.
    {
        TransMsgSlot slots[3];
        const std::u32string text{U'A', U'\U00020BB7', U'B'};
        const std::uint32_t n = imfw::emit_text(slots, 3, text);
        check(n == 3, "capacity 3 fits A + pair + would truncate B");
        const std::uint32_t n2 = imfw::emit_text(slots, 2, text);
        check(n2 == 1, "capacity 2 emits only the BMP char, no half pair");
    }

    // Capacity cap: at most `capacity` messages, never more.
    {
        TransMsgSlot slots[imfw::kMaxEmitMessages];
        std::u32string text;
        for (int i = 0; i < 100; ++i) text += U'x';
        const std::uint32_t n =
            imfw::emit_text(slots, imfw::kMaxEmitMessages, text);
        check(n == imfw::kMaxEmitMessages, "long text stops at the cap");
    }

    // TRANSMSGLIST layout (audit 2026-11-17 §2.1): the message array starts
    // after the capacity header. On the ILP32 Win32 target TRANSMESSAGE is
    // 4-byte aligned so the array follows the header at offset 4 with no
    // padding; LP64 hosts pad the pointer-sized fields, so the exact offset
    // there is sizeof(uint32_t) rounded up to the slot alignment. What must
    // hold everywhere: the header occupies its own leading bytes and is
    // followed by the first message.
    {
        struct ListLayout {
            std::uint32_t uMsgCount;
            TransMsgSlot msg;
        };
        check(offsetof(ListLayout, uMsgCount) == 0,
              "TRANSMSGLIST capacity header is the first field");
        check(offsetof(ListLayout, msg) >= sizeof(std::uint32_t),
              "TRANSMSGLIST message array never overlaps the header");
        check(sizeof(ListLayout) ==
                  offsetof(ListLayout, msg) + sizeof(TransMsgSlot),
              "TRANSMSGLIST[1] is header + exactly one message slot");
    }

    // DEF-030: standard IMM32 commit channel. One WM_IME_COMPOSITION slot
    // carrying GCS_RESULTSTR in lParam, independent of text length.
    {
        TransMsgSlot none{};
        check(none.message == 0, "uninitialised slot sanity");
        check(imfw::kImeCompositionMessage == 0x010F,
              "WM_IME_COMPOSITION constant matches Win32");
        check(imfw::kGcsResultStr == 0x0800,
              "GCS_RESULTSTR constant matches imm.h");
        check(imfw::emit_composition_commit(nullptr, 1, U"中") == 0,
              "composition commit: null slots emit nothing");
        check(imfw::emit_composition_commit(&none, 0, U"中") == 0,
              "composition commit: zero capacity emits nothing");
        check(imfw::emit_composition_commit(&none, 1, U"") == 0,
              "composition commit: empty text emits nothing");
    }
    {
        TransMsgSlot slots[imfw::kMaxEmitMessages];
        const std::u32string word = U"中华人民共和国";
        const std::uint32_t n =
            imfw::emit_composition_commit(slots, imfw::kMaxEmitMessages, word);
        check(n == 1, "composition commit emits exactly one message for a word");
        check(slots[0].message == imfw::kImeCompositionMessage &&
                  slots[0].wparam == 0 &&
                  slots[0].lparam == static_cast<std::intptr_t>(imfw::kGcsResultStr),
              "slot carries WM_IME_COMPOSITION with wParam 0 / GCS_RESULTSTR");

        // Capacity of one slot is enough (the result text lives in the IMC,
        // not in the TRANSMESSAGE array).
        TransMsgSlot one[1];
        check(imfw::emit_composition_commit(one, 1, word) == 1 &&
                  one[0].message == imfw::kImeCompositionMessage,
              "composition commit needs only one TRANSMESSAGE slot");

        // A non-BMP code point is still one composition commit (its UTF-16
        // surrogate pair is stored in the result string, not in the slot).
        TransMsgSlot pair[1];
        check(imfw::emit_composition_commit(pair, 1, U"\U00020BB7") == 1 &&
                  pair[0].lparam == static_cast<std::intptr_t>(imfw::kGcsResultStr),
              "composition commit covers non-BMP text in one slot");

        // Length bound: exactly kMaxResultUnits units is accepted; one more
        // must return 0 so the caller takes the WM_IME_CHAR fallback.
        TransMsgSlot limit_slots[1];
        const std::u32string at_limit(imfw::kMaxResultUnits, U'x');
        const std::u32string over_limit(imfw::kMaxResultUnits + 1, U'x');
        check(imfw::emit_composition_commit(limit_slots, 1, at_limit) == 1,
              "composition commit accepts exactly kMaxResultUnits units");
        check(imfw::emit_composition_commit(limit_slots, 1, over_limit) == 0,
              "composition commit refuses text over kMaxResultUnits (fallback)");
    }

    if (failures == 0) {
        // A0-4: the platform-neutral conversion is the reusable core; the
        // WM_IME_CHAR wrapper is built on top of it.
        {
            const std::u16string units = imfw::to_utf16_units(U"中A");
            check(units.size() == 2 && units[0] == 0x4E2D && units[1] == U'A',
                  "to_utf16_units maps BMP code points one-to-one");
            const std::u16string pair = imfw::to_utf16_units(U"\U00020BB7");
            check(pair.size() == 2 && pair[0] == 0xD842 && pair[1] == 0xDFB7,
                  "to_utf16_units emits a surrogate pair for non-BMP");
        }

        std::printf("emit_text contract OK\n");
        return 0;
    }
    return 1;
}
