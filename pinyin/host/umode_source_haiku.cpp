// RosPinyin - Simplified Chinese pinyin IME for ReactOS
// SPDX-License-Identifier: MIT
//
// Haiku half of the lazy U-mode data source: read rospinyin-umode.dat next
// to rospinyin.dat in the per-user data directory, verify size + SHA-256,
// then parse. Missing or invalid data silently disables U-mode only.

#include <rospinyin/umode_index.hpp>

#include <tools/umode/umode_guard.hpp>

#include <FindDirectory.h>
#include <File.h>
#include <Path.h>
#include <SupportDefs.h>

#include <string>

namespace rospinyin::umode {

std::shared_ptr<const UModeIndex> load_umode_index() {
    const directory_which candidates[] = {
        B_USER_DATA_DIRECTORY,
        B_USER_NONPACKAGED_DATA_DIRECTORY,
    };
    for (directory_which which : candidates) {
        BPath dir;
        if (find_directory(which, &dir) != B_OK) continue;
        if (dir.Append("rospinyin") != B_OK) continue;
        BPath path(dir);
        if (path.Append("rospinyin-umode.dat") != B_OK) continue;
        BFile file(path.Path(), B_READ_ONLY);
        if (file.InitCheck() != B_OK) continue;
        off_t size = 0;
        if (file.GetSize(&size) != B_OK ||
            size != static_cast<off_t>(kUmodeSize)) {
            continue;
        }
        std::string bytes(static_cast<std::size_t>(size), '\0');
        const ssize_t read = file.Read(bytes.data(), bytes.size());
        if (read < 0 || static_cast<std::size_t>(read) != bytes.size()) continue;
        if (!UModeIndex::verify_guard(bytes)) continue;
        return UModeIndex::parse(std::move(bytes));
    }
    return nullptr;
}

}  // namespace rospinyin::umode
