// RosPinyin TIP - fixed GUIDs for the LiberNT T0 probe
// SPDX-License-Identifier: MIT
//
// These GUIDs are part of the installed identity. Do not regenerate them:
// changing either one between builds would leave an orphaned language profile
// in every guest that has already registered the TIP.
//
// All GUIDs are defined here instead of relying on msctf.h's EXTERN_C consts.
// MinGW resolves those from an import library, which makes the T0 probe depend
// on a second link artifact for no functional reason; the values below are the
// published TSF values (verified against mingw-w64's msctf-uuid.c).

#pragma once

#include <windows.h>

namespace rospinyin::tip {

// CLSID of the T0 text service and its language profile. Generated once,
// 2026-12-08, and frozen for the whole LiberNT track.
inline const GUID kClsidRosPinyinTip = {
    0xa45da680, 0x5da9, 0x4f56, {0xba, 0xb7, 0x94, 0x77, 0xdc, 0xdb, 0x62, 0xa6}};
inline const GUID kGuidRosPinyinTipProfile = {
    0xc0f7af71, 0x7740, 0x40f7, {0xb9, 0x31, 0xe3, 0x09, 0xa3, 0x59, 0x66, 0x18}};

// Published TSF identifiers.
inline const GUID kClsidTfCategoryMgr = {
    0xa4b544a1, 0x438d, 0x4b41, {0x93, 0x25, 0x86, 0x95, 0x23, 0xe2, 0xd6, 0xc7}};
inline const GUID kCatTipKeyboard = {
    0x34745c63, 0xb2f0, 0x4784, {0x8b, 0x67, 0x5e, 0x12, 0xc8, 0x70, 0x1a, 0x31}};

inline const GUID kIidIUnknown = {
    0x00000000, 0x0000, 0x0000, {0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46}};
// IID_IClassFactory. This one is not a TSF identifier but the base COM
// contract: every caller (ole32, cicCreateInprocInstance) asks for it when it
// wants the class factory, so a wrong value here means DllGetClassObject can
// never hand out a factory and the text service is never even instantiated.
// The published value is 00000001-0000-0000-C000-000000000046 and the only
// field that differs from IUnknown is Data1 (1 vs 0) -- which is exactly the
// byte that was mistyped on 2026-12-08 and cost a full round of platform
// debugging on LiberNT. Guarded below by a field-level static_assert.
inline constexpr GUID kIidIClassFactory = {
    0x00000001, 0x0000, 0x0000, {0xc0, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x46}};
static_assert(kIidIClassFactory.Data1 == 0x00000001,
              "IID_IClassFactory must be 00000001-...: callers ask for the "
              "published value, any other Data1 means E_NOINTERFACE forever");
static_assert(kIidIClassFactory.Data2 == 0x0000 && kIidIClassFactory.Data3 == 0x0000,
              "IID_IClassFactory must keep the 0000-0000 pair of the COM base IIDs");
inline const GUID kIidITfTextInputProcessor = {
    0xaa80e7f7, 0x2021, 0x11d2, {0x93, 0xe0, 0x00, 0x60, 0xb0, 0x67, 0xb8, 0x6e}};
inline const GUID kIidITfKeyEventSink = {
    0xaa80e7f5, 0x2021, 0x11d2, {0x93, 0xe0, 0x00, 0x60, 0xb0, 0x67, 0xb8, 0x6e}};
inline const GUID kIidITfKeystrokeMgr = {
    0xaa80e7f0, 0x2021, 0x11d2, {0x93, 0xe0, 0x00, 0x60, 0xb0, 0x67, 0xb8, 0x6e}};
inline const GUID kIidITfInsertAtSelection = {
    0x55ce16ba, 0x3014, 0x41c1, {0x9c, 0xeb, 0xfa, 0xde, 0x14, 0x46, 0xac, 0x6c}};
inline const GUID kIidITfCategoryMgr = {
    0xc3acefb5, 0xf69d, 0x4905, {0x93, 0x8f, 0xfc, 0xad, 0xcf, 0x4b, 0xe8, 0x30}};
// ITfEditSession is what RequestEditSession hands to the platform and what a
// host may QueryInterface for before calling DoEditSession. Same 2021-11d2
// family as the other TSF interfaces; value taken from msctf.idl.
inline const GUID kIidITfEditSession = {
    0xaa80e803, 0x2021, 0x11d2, {0x93, 0xe0, 0x00, 0x60, 0xb0, 0x67, 0xb8, 0x6e}};

inline bool same_guid(const GUID& a, const GUID& b) noexcept {
    return a.Data1 == b.Data1 && a.Data2 == b.Data2 && a.Data3 == b.Data3 &&
           a.Data4[0] == b.Data4[0] && a.Data4[1] == b.Data4[1] &&
           a.Data4[2] == b.Data4[2] && a.Data4[3] == b.Data4[3] &&
           a.Data4[4] == b.Data4[4] && a.Data4[5] == b.Data4[5] &&
           a.Data4[6] == b.Data4[6] && a.Data4[7] == b.Data4[7];
}

// Some MinGW-w64 headers predate these TSF constants. The numeric values are
// fixed by the TSF ABI and are not policy decisions.
//
// NOTE: TF_IAF_* (ITfRange::SetText) is NOT an ITfInsertAtSelection flag. T0
// shipped TF_IAF_APPEND (0x1) into InsertTextAtSelection, where 0x1 means
// TF_IAS_NOQUERY and requires ppRange == nullptr; the guest crashed inside
// textinputframework.dll at that call (0xc0000005). Only TF_IAS_* may be used
// with InsertTextAtSelection, so the wrong constant is deliberately not
// redefined here.
#ifndef TF_IAS_NOQUERY
#define TF_IAS_NOQUERY 0x00000001
#endif
#ifndef TF_IAS_QUERYONLY
#define TF_IAS_QUERYONLY 0x00000002
#endif
#ifndef ILOT_UNINSTALL
#define ILOT_UNINSTALL 0x00000001
#endif

}  // namespace rospinyin::tip
