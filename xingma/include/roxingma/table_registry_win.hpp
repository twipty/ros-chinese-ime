// RosXingMa - shape-code IME for ReactOS
// SPDX-License-Identifier: MIT
//
// Win32 adapter for the P4 registry model. All keys live under HKCU so the
// configuration tool runs without administrator rights; the read side in
// table_source_win.cpp consumes the same values.

#pragma once

#include <roxingma/table_registry.hpp>

#include <string>
#include <vector>

namespace roxingma {
namespace config {

class Win32TableStore {
public:
    bool load_settings(UserSettings& out) const;
    bool save_settings(const UserSettings& in) const;

    bool load_table(const std::string& id, TableRecord& out) const;
    bool save_table(const TableRecord& in) const;
    bool remove_table(const std::string& id) const;
    std::vector<std::string> list_ids() const;

    // %APPDATA%\RosXingMa as UTF-8.
    bool appdata_dir(std::string& out) const;
};

}  // namespace config
}  // namespace roxingma
