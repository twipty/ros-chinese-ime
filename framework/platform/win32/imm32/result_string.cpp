// imfw — reusable IMM32 input-method framework for ReactOS
// SPDX-License-Identifier: MIT
//
// DEF-030, leg A: write the committed UTF-16 string into the input context's
// COMPOSITIONSTRING (RESULTSTR) so ImmGetCompositionStringW(GCS_RESULTSTR)
// returns it to Firefox / Chromium / GTK / SDL / AWT / Tk / Qt. Before this,
// commits were only WM_IME_CHAR TRANSMESSAGEs and those frameworks swallowed
// them. Any failure here returns false and the caller keeps the old path.

#include "result_string.h"

#include "imm32_ddk.h"

#include <imfw/emit_text.hpp>

#include <cstdint>
#include <cstring>

namespace imfw {
namespace win32 {
namespace {

constexpr DWORD kResultAlign = 4;

DWORD align_up(DWORD n) noexcept {
    return (n + kResultAlign - 1) & ~(kResultAlign - 1);
}

}  // namespace

bool write_result_string(rpimm::InputContext hIMC,
                         const std::u16string& units) {
    if (hIMC == nullptr || units.empty() ||
        units.size() > imfw::kMaxResultUnits) {
        return false;
    }

    const HIMC himc = reinterpret_cast<HIMC>(hIMC);
    rpimm::ddk::LPINPUTCONTEXT pIC = ImmLockIMC(himc);
    if (pIC == nullptr) return false;
    if (pIC->hCompStr == nullptr) {
        ImmUnlockIMC(himc);
        return false;
    }

    // kMaxResultUnits (4096) bounds both terms, so this cannot overflow.
    const DWORD header = static_cast<DWORD>(sizeof(rpimm::ddk::CompositionString));
    const DWORD units_bytes = static_cast<DWORD>(units.size() * sizeof(char16_t));
    const DWORD need = align_up(header + units_bytes);

    // The IMC is created with only sizeof(COMPOSITIONSTRING) bytes; make room
    // for the result string before touching it.
    if (ImmGetIMCCSize(pIC->hCompStr) < need) {
        HIMCC grown = ImmReSizeIMCC(pIC->hCompStr, need);
        if (grown == nullptr) {
            ImmUnlockIMC(himc);
            return false;
        }
        pIC->hCompStr = grown;
    }
    const DWORD capacity = ImmGetIMCCSize(pIC->hCompStr);
    if (capacity < need) {
        ImmUnlockIMC(himc);
        return false;
    }

    rpimm::ddk::LPCOMPOSITIONSTRING pCS =
        static_cast<rpimm::ddk::LPCOMPOSITIONSTRING>(ImmLockIMCC(pIC->hCompStr));
    if (pCS == nullptr) {
        ImmUnlockIMC(himc);
        return false;
    }

    // We never publish a compositing string (GCS_COMPSTR): only the final
    // result is written, and every other lens/offsets field stays zero.
    std::memset(pCS, 0, sizeof(rpimm::ddk::CompositionString));
    pCS->dwSize = capacity;
    pCS->dwResultStrLen = static_cast<DWORD>(units.size());  // in WCHARs
    pCS->dwResultStrOffset = header;
    std::memcpy(reinterpret_cast<BYTE*>(pCS) + header, units.data(),
                units_bytes);

    ImmUnlockIMCC(pIC->hCompStr);
    ImmUnlockIMC(himc);
    return true;
}

}  // namespace win32
}  // namespace imfw
