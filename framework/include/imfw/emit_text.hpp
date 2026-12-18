// imfw — reusable IMM32 input-method framework for ReactOS
// SPDX-License-Identifier: MIT
//
// Framework gap G1, closed here: commits used to emit a single WM_IME_CHAR
// (commit_text[0]), which made multi-codepoint word candidates impossible —
// the candidate window could show a word but selecting it typed only its
// first character. This module emits one WM_IME_CHAR TRANSMESSAGE per UTF-16
// code unit, so words commit whole and non-BMP characters survive as
// surrogate pairs.
//
// A0-4 split: the *pure* part (UTF-32 -> UTF-16 code units) is now
// to_utf16_units(), which any frontend can use — Haiku be:string and TSF
// SetText need the same code units but not an IMM32 TRANSMESSAGE. The IMM32
// slot struct + WM_IME_CHAR constants below are a data-only projection of
// the Win32 contract kept here for the host-tested emit_text() helper; no
// Windows header is involved. A second frontend calls to_utf16_units()
// directly and never names TransMsgSlot.
//
// Windows-free on purpose: the UTF-16 conversion logic is exactly the part
// that regressed historically, so it lives in imfw-engine and is unit-tested
// on the Linux host like everything else in framework/src.

#pragma once

#include <cstdint>
#include <string>

namespace imfw {

// A0-4: the platform-neutral conversion. One UTF-16 code unit per element;
// non-BMP code points become a high + low surrogate pair. This is the value
// Haiku (be:string) and TSF (SetText) consume.
std::u16string to_utf16_units(const std::u32string& text);

// Layout-compatible with the IMM32 TRANSMESSAGE
//   {UINT uMsg; WPARAM wParam; LPARAM lParam;}
// The host layer reinterpret_casts its real TRANSMESSAGE array here
// (guarded by a static_assert) so no Windows header is needed to test.
// A0-4: Win32-contract data; second frontends use to_utf16_units() instead.
struct TransMsgSlot {
    std::uint32_t message;
    std::uintptr_t wparam;
    std::intptr_t lparam;
};

constexpr std::uint32_t kImeCharMessage = 0x0286;      // WM_IME_CHAR
constexpr std::uint32_t kImeCompositionMessage = 0x010F; // WM_IME_COMPOSITION
constexpr std::uint32_t kGcsResultStr = 0x0800;          // GCS_RESULTSTR

// The IMM32 DDK contract allows up to 256 TRANSMESSAGEs per ImeToAsciiEx
// call; cap well below that — no pinyin/shape candidate comes anywhere near.
// Also caps how many UTF-16 code units one composition commit may carry.
constexpr std::uint32_t kMaxEmitMessages = 32;
constexpr std::uint32_t kMaxResultUnits = 4096;

// Emit committed text through the standard IMM32 channel: one
// WM_IME_COMPOSITION TRANSMESSAGE carrying GCS_RESULTSTR in lParam. The text
// itself is written into the input context's COMPOSITIONSTRING by the host
// before this slot is returned (DEF-030); consumers call
// ImmGetCompositionStringW(GCS_RESULTSTR) to read it. Returns 1 slot written,
// or 0 when there is nothing to commit / no capacity / the text exceeds
// kMaxResultUnits (the host then falls back to emit_text()).
std::uint32_t emit_composition_commit(TransMsgSlot* slots,
                                      std::uint32_t capacity,
                                      const std::u32string& text);

// Legacy fallback (kept for hosts whose IMC can not be written): emit
// committed text as WM_IME_CHAR messages, one message per UTF-16 code unit
// (non-BMP code points become a high + low surrogate pair). Returns the
// number of slots written; stops early (with everything written so far kept
// well-formed — no dangling half surrogate) when capacity runs out.
std::uint32_t emit_text(TransMsgSlot* slots, std::uint32_t capacity,
                        const std::u32string& text);

}  // namespace imfw
