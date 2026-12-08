// RosPinyin TIP - T5 msctf.h interface probe
// SPDX-License-Identifier: MIT
//
// Compiled by the MINGW64 CI job. If a fixed MinGW-w64 version ships an msctf.h
// that lacks or reshapes one of these interfaces, this file fails the build
// with a precise error instead of letting the TIP crash at activation time.
// No TIP logic lives here.

#include <msctf.h>
#include <windows.h>

#include <type_traits>

#include "guids.hpp"

// TfEditCookie / TfClientId are DWORDs in every TSF version we target.
static_assert(sizeof(TfEditCookie) == sizeof(DWORD),
              "TfEditCookie must stay DWORD-shaped");
static_assert(sizeof(TfClientId) == sizeof(DWORD),
              "TfClientId must stay DWORD-shaped");

using OnKeyDownFn = HRESULT (STDMETHODCALLTYPE ITfKeyEventSink::*)(
    ITfContext*, WPARAM, LPARAM, WINBOOL*);
using OnTestKeyDownFn = HRESULT (STDMETHODCALLTYPE ITfKeyEventSink::*)(
    ITfContext*, WPARAM, LPARAM, WINBOOL*);
using RequestEditSessionFn = HRESULT (STDMETHODCALLTYPE ITfContext::*)(
    TfClientId, ITfEditSession*, DWORD, HRESULT*);
using InsertTextFn = HRESULT (STDMETHODCALLTYPE ITfInsertAtSelection::*)(
    TfEditCookie, DWORD, const WCHAR*, LONG, ITfRange**);
using AdviseKeySinkFn = HRESULT (STDMETHODCALLTYPE ITfKeystrokeMgr::*)(
    TfClientId, ITfKeyEventSink*, WINBOOL);
using RegisterProfileFn = HRESULT (STDMETHODCALLTYPE ITfInputProcessorProfiles::*)(
    REFCLSID);
using RegisterCategoryFn = HRESULT (STDMETHODCALLTYPE ITfCategoryMgr::*)(
    REFCLSID, REFGUID, REFGUID);

static_assert(std::is_same<decltype(&ITfKeyEventSink::OnKeyDown),
                           OnKeyDownFn>::value,
              "ITfKeyEventSink::OnKeyDown signature changed");
static_assert(std::is_same<decltype(&ITfKeyEventSink::OnTestKeyDown),
                           OnTestKeyDownFn>::value,
              "ITfKeyEventSink::OnTestKeyDown signature changed");
static_assert(std::is_same<decltype(&ITfContext::RequestEditSession),
                           RequestEditSessionFn>::value,
              "ITfContext::RequestEditSession signature changed");
static_assert(std::is_same<decltype(&ITfInsertAtSelection::InsertTextAtSelection),
                           InsertTextFn>::value,
              "ITfInsertAtSelection::InsertTextAtSelection signature changed");
static_assert(std::is_same<decltype(&ITfKeystrokeMgr::AdviseKeyEventSink),
                           AdviseKeySinkFn>::value,
              "ITfKeystrokeMgr::AdviseKeyEventSink signature changed");
static_assert(std::is_same<decltype(&ITfInputProcessorProfiles::Register),
                           RegisterProfileFn>::value,
              "ITfInputProcessorProfiles::Register signature changed");
static_assert(std::is_same<decltype(&ITfCategoryMgr::RegisterCategory),
                           RegisterCategoryFn>::value,
              "ITfCategoryMgr::RegisterCategory signature changed");

namespace rospinyin::tip {

// Referenced by the link step so this TU cannot be optimised away entirely.
int tsf_probe_ok() {
    return static_cast<int>(same_guid(kClsidRosPinyinTip, kClsidRosPinyinTip) ? 1 : 0);
}

}  // namespace rospinyin::tip
