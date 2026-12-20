// RosPinyin - Simplified Chinese pinyin IME for ReactOS
// SPDX-License-Identifier: MIT
// See LICENSE and NOTICE.txt at the repository root.
//
// Haiku half of the scheme-owned data source (A2-1): read rospinyin.dat and
// rospinyin-lexicon.dat from the per-user data directory through BFile, and
// parse them through the SAME generic imfw::CodeTable + lexicon_guard policy
// as the Win32 half (pinyin/host/dat_source_win.cpp). The only platform
// difference is the file read; the hard-failure policy is shared verbatim.
//
// M4 rule carried over unchanged: the word list is mandatory. A missing,
// truncated, corrupt or hash-mismatched file makes load_system_table()
// return nullptr rather than silently offering single-character input.
//
// Built into rospinyin-engine on Haiku (pinyin/CMakeLists.txt, A2-2), which is
// also where ROSPINYIN_REQUIRE_SYSTEM_TABLE compiles out the weak stub so a
// build without this real implementation fails at link time.

#include <rospinyin/dat_source.hpp>

#include <rospinyin/lexicon_guard.hpp>
#include <rospinyin/pinyin.hpp>

#include <FindDirectory.h>
#include <File.h>
#include <Path.h>
#include <SupportDefs.h>

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace rospinyin {
namespace {

constexpr const char* kDatFilename = "rospinyin.dat";
constexpr const char* kLexiconFilename = "rospinyin-lexicon.dat";

// Read a whole file into `bytes`. Returns a LexiconStatus so the caller can
// distinguish Missing / Truncated the same way the Win32 half does.
lexicon::LexiconStatus read_file(const BPath& path,
                                  std::vector<char>& bytes) {
    BFile file(path.Path(), B_READ_ONLY);
    status_t status = file.InitCheck();
    if (status != B_OK) return lexicon::LexiconStatus::Missing;

    off_t size = 0;
    status = file.GetSize(&size);
    if (status != B_OK || size <= 0) return lexicon::LexiconStatus::Truncated;

    bytes.resize(static_cast<std::size_t>(size));
    const ssize_t read = file.Read(bytes.data(), bytes.size());
    if (read < 0 || static_cast<std::size_t>(read) != bytes.size()) {
        return lexicon::LexiconStatus::Truncated;
    }
    return lexicon::LexiconStatus::Ok;
}

// The mandatory word list: classify() pins size/magic/version/SHA-256, then
// CodeTable validates the structure. Every non-Ok state is a hard failure.
lexicon::LexiconStatus try_load_lexicon(const BPath& dir,
                                         imfw::CodeTable& table) {
    BPath path(dir);
    path.Append(kLexiconFilename);
    std::vector<char> bytes;
    const lexicon::LexiconStatus read_status = read_file(path, bytes);
    if (read_status != lexicon::LexiconStatus::Ok) return read_status;

    const lexicon::LexiconStatus status = lexicon::classify(
        reinterpret_cast<const std::uint8_t*>(bytes.data()), bytes.size());
    if (status != lexicon::LexiconStatus::Ok) return status;

    if (table.load_lexicon_dat(std::string_view(bytes.data(), bytes.size()),
                               &rospinyin::pinyin::syllable_of) == 0) {
        return lexicon::LexiconStatus::Corrupt;
    }
    return lexicon::LexiconStatus::Ok;
}

// Resolve the per-user data directory that actually holds the tables.
// Haiku R1's package layout mounts B_USER_DATA_DIRECTORY (~/config/data)
// read-only, so a self-published hpkg or manual install must live under
// B_USER_NONPACKAGED_DATA_DIRECTORY (~/config/non-packaged/data) instead.
// Probe the classic path first (older/plain installs), then the non-packaged
// path; pick the first one that can actually open the .dat. This keeps A5-2's
// "no root privileges needed" guarantee on both layouts.
static bool resolve_data_dir(BPath& out) {
    const directory_which candidates[] = {
        B_USER_DATA_DIRECTORY,
        B_USER_NONPACKAGED_DATA_DIRECTORY,
    };
    for (directory_which which : candidates) {
        BPath dir;
        if (find_directory(which, &dir) != B_OK) continue;
        if (dir.Append("rospinyin") != B_OK) continue;
        BPath probe(dir);
        if (probe.Append(kDatFilename) != B_OK) continue;
        BFile file(probe.Path(), B_READ_ONLY);
        if (file.InitCheck() == B_OK) {
            out = dir;
            return true;
        }
    }
    return false;
}

}  // namespace

TablePtr load_system_table() {
    // Per-user data dir (A5-2 layout): ~/config/data/rospinyin/, with a
    // package-layout fallback to ~/config/non-packaged/data/rospinyin/.
    BPath dir;
    if (!resolve_data_dir(dir)) return nullptr;

    BPath datPath(dir);
    if (datPath.Append(kDatFilename) != B_OK) return nullptr;
    std::vector<char> bytes;
    if (read_file(datPath, bytes) != lexicon::LexiconStatus::Ok) return nullptr;

    auto table = std::make_shared<imfw::CodeTable>();
    if (table->load_dat(std::string_view(bytes.data(), bytes.size()),
                        &rospinyin::pinyin::syllable_of) == 0) {
        return nullptr;
    }

    // M4: the word list is mandatory; any rejection state refuses the table.
    if (try_load_lexicon(dir, *table) != lexicon::LexiconStatus::Ok) {
        return nullptr;
    }
    return table;
}

}  // namespace rospinyin
