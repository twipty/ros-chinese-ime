// imfw — reusable IMM32 input-method framework for ReactOS
// SPDX-License-Identifier: MIT
//
// Minimal DDK-side mirror of the two IMM32 data structures and the ImmLockIMC
// family the standard commit path needs (DEF-030).
//
// Why this header exists: the client <imm.h> shipped by MinGW-w64 declares
// neither COMPOSITIONSTRING/INPUTCONTEXT nor the DDK locking calls; those live
// in ReactOS's <ddk/immdev.h>, which MinGW-w64 does not ship. ReactOS 0.4.16
// and master both export the locking family from imm32.dll (imm32.spec:
// ImmLockIMC, ImmUnlockIMC, ImmLockIMCC, ImmUnlockIMCC, ImmReSizeIMCC,
// ImmGetIMCCSize), so the DLL only needs matching prototypes and layouts.
//
// Layouts below are mirrors of sdk/include/ddk/immdev.h in ReactOS and use
// standard Win32 field types so both ILP32 and LLP64 compute the same offsets
// the DDK does. The ILP32 offset of hCompStr (0x118) is pinned by the ReactOS
// DDK itself (C_ASSERT in immdev.h); x64 has no such DDK assertion to compare
// against, so the c++ static_assert is ILP32-only on purpose (both widths are
// still compiled).

#pragma once

#include <windows.h>
#include <imm.h>

#include <cstddef>

namespace rpimm {
namespace ddk {

// Mirror of tagCOMPOSITIONSTRING (25 DWORDs = 100 bytes). Only dwSize,
// dwResultStrLen and dwResultStrOffset are written by the IME commit path.
struct CompositionString {
    DWORD dwSize;
    DWORD dwCompReadAttrLen;
    DWORD dwCompReadAttrOffset;
    DWORD dwCompReadClauseLen;
    DWORD dwCompReadClauseOffset;
    DWORD dwCompReadStrLen;
    DWORD dwCompReadStrOffset;
    DWORD dwCompAttrLen;
    DWORD dwCompAttrOffset;
    DWORD dwCompClauseLen;
    DWORD dwCompClauseOffset;
    DWORD dwCompStrLen;
    DWORD dwCompStrOffset;
    DWORD dwCursorPos;
    DWORD dwDeltaStart;
    DWORD dwResultReadClauseLen;
    DWORD dwResultReadClauseOffset;
    DWORD dwResultReadStrLen;
    DWORD dwResultReadStrOffset;
    DWORD dwResultClauseLen;
    DWORD dwResultClauseOffset;
    DWORD dwResultStrLen;
    DWORD dwResultStrOffset;
    DWORD dwPrivateSize;
    DWORD dwPrivateOffset;
};

// Mirror of tagINPUTCONTEXT (sdk/include/ddk/immdev.h). The DDK pins
// hCompStr == 0x118 on ILP32; that is the only member this path touches.
struct InputContext {
    HWND hWnd;
    BOOL fOpen;
    POINT ptStatusWndPos;
    POINT ptSoftKbdPos;
    DWORD fdwConversion;
    DWORD fdwSentence;
    union {
        LOGFONTA A;
        LOGFONTW W;
    } lfFont;
    COMPOSITIONFORM cfCompForm;
    CANDIDATEFORM cfCandForm[4];
    HIMCC hCompStr;
    HIMCC hCandInfo;
    HIMCC hGuideLine;
    HIMCC hPrivate;
    DWORD dwNumMsgBuf;
    HIMCC hMsgBuf;
    DWORD fdwInit;
    DWORD dwReserve[3];
};

using LPCOMPOSITIONSTRING = CompositionString*;
using LPINPUTCONTEXT = InputContext*;

static_assert(sizeof(CompositionString) == 100,
              "COMPOSITIONSTRING must match ReactOS DDK (25 DWORDs)");
static_assert(offsetof(CompositionString, dwResultStrLen) == 84 &&
                  offsetof(CompositionString, dwResultStrOffset) == 88,
              "ResultStr fields must match COMPOSITIONSTRING layout");

#if defined(_WIN32) && !defined(_WIN64)
static_assert(offsetof(InputContext, hCompStr) == 0x118,
              "INPUTCONTEXT.hCompStr must match ReactOS DDK C_ASSERT (0x118)");
#endif

}  // namespace ddk
}  // namespace rpimm

// The DDK exports used to write the composition string. Declared once, here,
// so the implementation and any future probe agree on the signatures.
extern "C" {

rpimm::ddk::LPINPUTCONTEXT WINAPI ImmLockIMC(HIMC hIMC);
BOOL WINAPI ImmUnlockIMC(HIMC hIMC);

HIMCC WINAPI ImmReSizeIMCC(HIMCC hIMCC, DWORD dwSize);
DWORD WINAPI ImmGetIMCCSize(HIMCC hIMCC);
LPVOID WINAPI ImmLockIMCC(HIMCC hIMCC);
BOOL WINAPI ImmUnlockIMCC(HIMCC hIMCC);

}  // extern "C"
