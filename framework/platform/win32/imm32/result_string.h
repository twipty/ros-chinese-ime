// imfw — reusable IMM32 input-method framework for ReactOS
// SPDX-License-Identifier: MIT
//
// Writes a committed UTF-16 string into the input context's COMPOSITIONSTRING
// so that IMM32's standard WM_IME_COMPOSITION / GCS_RESULTSTR channel can hand
// it to the target application (DEF-030). See imm32_ddk.h for the DDK mirror.

#pragma once

#include "imm32_abi.h"

#include <string>

namespace imfw {
namespace win32 {

// Store `units` as the RESULTSTR of hIMC. Returns false on any failure (null
// context, missing/locked IMC, reallocation failure, oversized text); the
// caller then falls back to the legacy WM_IME_CHAR TRANSMESSAGEs.
bool write_result_string(rpimm::InputContext hIMC, const std::u16string& units);

}  // namespace win32
}  // namespace imfw
