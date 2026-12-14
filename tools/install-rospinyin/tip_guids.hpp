// RosPinyin - Simplified Chinese pinyin IME for ReactOS
// SPDX-License-Identifier: MIT
// See LICENSE and NOTICE.txt at the repository root.
//
// R3: the identifiers the CLI needs to recognise and report a LiberNT TIP
// installation. They are string forms on purpose -- this tool never links
// msctf/ole32 and never instantiates the text service; it only asks the
// registry "is this CLSID registered" and spawns the native regsvr32 for the
// actual register/unregister work.
//
// The values are DUPLICATED from ../tip/guids.hpp (which owns the frozen
// GUIDs as binary structs). tools/check_m1.py cross-checks this header against
// that file, so a future GUID edit cannot drift into two identities.

#ifndef ROSPINYIN_INSTALLER_TIP_GUIDS_HPP
#define ROSPINYIN_INSTALLER_TIP_GUIDS_HPP

#include <string_view>

namespace rospinyin {
namespace installer {
namespace tip {

inline constexpr std::wstring_view kClsid =
    L"{A45DA680-5DA9-4F56-BAB7-9477DCDB62A6}";
inline constexpr std::wstring_view kProfile =
    L"{C0F7AF71-7740-40F7-B931-E309A3596618}";
// InstallLayoutOrTip / TSF layout-string form: "<lang>:<CLSID><Profile>".
inline constexpr std::wstring_view kLayoutId =
    L"0804:{A45DA680-5DA9-4F56-BAB7-9477DCDB62A6}"
    L"{C0F7AF71-7740-40F7-B931-E309A3596618}";

inline constexpr wchar_t kTipDllFileName[] = L"rospinyin-tip.dll";

}  // namespace tip
}  // namespace installer
}  // namespace rospinyin

#endif  // ROSPINYIN_INSTALLER_TIP_GUIDS_HPP
