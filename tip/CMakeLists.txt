# RosPinyin TIP - LiberNT TSF/TIP frontend (R2/T1)
# SPDX-License-Identifier: MIT
#
# This is a second frontend, never part of the ReactOS .ime product. The win64
# presets opt in with ROSPINYIN_BUILD_TIP=ON; it is amd64 only because the
# official LiberNT images are amd64 (PRE-3) and i386 TSF is out of scope.
#
# T1 assembles the same engine/scheme/data as rospinyin.ime and replaces only
# the host layer: framework/platform/win32/tsf/ holds the session store, the
# imfw::Host adapter and the native-key translation.

if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "rospinyin-tip T0 targets amd64 only; use win64-mingw or win64-cross")
endif()

add_library(rospinyin-tip SHARED
    # T1: the one scheme registration file, shared with rospinyin.ime.
    "${PROJECT_SOURCE_DIR}/ime/scheme_reg.cpp"
    ../framework/platform/win32/tsf/tsf_session.cpp
    ../framework/platform/win32/tsf/tsf_key_map.cpp
    tsf_server.cpp
    tsf_text_service.cpp
    tsf_key_sink.cpp
    tsf_edit_session.cpp
    tsf_register.cpp
    tsf_probe.cpp
    # R3/T4: toolbar + tray icon under TSF (platform language bar is E_NOTIMPL)
    tsf_toolbar.cpp
    tsf_tray.cpp
    rospinyin-tip.def
    tip_res.rc)

set_source_files_properties(tip_res.rc PROPERTIES
    OBJECT_DEPENDS "${PROJECT_SOURCE_DIR}/ime/version.h")

target_include_directories(rospinyin-tip PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}"
    "${PROJECT_SOURCE_DIR}/ime"
    "${PROJECT_SOURCE_DIR}/pinyin/include"
    "${PROJECT_SOURCE_DIR}/framework/platform/win32/imm32"
    "${PROJECT_SOURCE_DIR}/framework/platform/win32/ui"
    "${PROJECT_SOURCE_DIR}/framework/platform/win32/tsf")

# The T1 frontend links the SAME scheme/engine as rospinyin.ime and the shared
# Win32 popup layer; imfw-win32-ui brings imfw-win32-imm32 through the existing
# static-library cycle, but only the pieces the UI actually calls are pulled
# into the TIP (the IMM32 DllMain object is not one of them).
target_link_libraries(rospinyin-tip PRIVATE
    rospinyin-engine
    imfw-engine
    imfw-win32-ui
    imfw-win32-imm32
    msctf ole32 user32 advapi32 gdi32 shell32)

# InstallLayoutOrTip is resolved dynamically from input.dll, so it is not in
# the import table; msctf/ole32 are, and R3 will assert that explicitly.

rospinyin_static_runtime(rospinyin-tip CXX)
rospinyin_reproducible_pe(rospinyin-tip CXX)

set_target_properties(rospinyin-tip PROPERTIES
    PREFIX ""
    SUFFIX ".dll"
    OUTPUT_NAME "rospinyin-tip")
