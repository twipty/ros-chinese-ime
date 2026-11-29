// RosXingMa - shape-code IME for ReactOS
// SPDX-License-Identifier: MIT
//
// Windows-only, read-only view of the active table registered by the P4
// configuration tool. Layout: XINGMA-PLAN §4.3. No registry writes here.

#pragma once

#include <roxingma/shape_store.hpp>

namespace roxingma {

class Win32TableSource final : public TableSource {
public:
    // Seqlock read: Revision -> ActiveTable -> Tables\<id>\Path -> Revision.
    // Retry once on mismatch; if it stays inconsistent, replay the last good
    // descriptor so ShapeStore keeps its current table ("this round: no swap").
    bool current(TableDescriptor& out) const override;

private:
    mutable TableDescriptor last_good_;
    mutable bool has_last_good_ = false;
};

// Reads a dat through a UTF-8 path using CreateFileW, bypassing the ANSI CRT
// path limit. Injected into ShapeDatLoader by the assembly.
bool win32_dat_reader(const std::string& path, std::string& bytes);

}  // namespace roxingma
