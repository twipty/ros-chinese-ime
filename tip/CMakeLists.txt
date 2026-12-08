# RosPinyin TIP - LiberNT TSF/TIP T0 probe target
# SPDX-License-Identifier: MIT
#
# This is a second frontend, never part of the ReactOS .ime product. The win64
# presets opt in with ROSPINYIN_BUILD_TIP=ON; T0 is amd64 only because the
# official LiberNT images are amd64 (PRE-3) and i386 TSF is out of scope.

if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "rospinyin-tip T0 targets amd64 only; use win64-mingw or win64-cross")
endif()

add_library(rospinyin-tip SHARED
    tsf_server.cpp
    tsf_text_service.cpp
    tsf_key_sink.cpp
    tsf_edit_session.cpp
    tsf_register.cpp
    tsf_probe.cpp
    rospinyin-tip.def
    tip_res.rc)

set_source_files_properties(tip_res.rc PROPERTIES
    OBJECT_DEPENDS "${PROJECT_SOURCE_DIR}/ime/version.h")

target_include_directories(rospinyin-tip PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}"
    "${PROJECT_SOURCE_DIR}/ime")

# msctf for TSF, ole32 for COM, user32/advapi32 for the dialog/registry probes
# used by the T0 evidence steps. InstallLayoutOrTip is resolved dynamically
# from input.dll, so it is not in the import table.
target_link_libraries(rospinyin-tip PRIVATE msctf ole32 user32 advapi32)

rospinyin_static_runtime(rospinyin-tip CXX)
rospinyin_reproducible_pe(rospinyin-tip CXX)

set_target_properties(rospinyin-tip PROPERTIES
    PREFIX ""
    SUFFIX ".dll"
    OUTPUT_NAME "rospinyin-tip")
