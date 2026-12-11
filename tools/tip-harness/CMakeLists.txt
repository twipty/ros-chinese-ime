# RosPinyin TIP harness - observable host for the LiberNT T0 chain
# SPDX-License-Identifier: MIT
#
# A diagnostic executable, not a product: it exists so that the eight links of
# "key -> EDIT" can be observed one by one instead of being guessed from what
# Notepad finally shows. It is OFF by default (see the root CMakeLists.txt) and
# only the win64 presets turn it on, because T0 is amd64 only.

if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "rospinyin-tip-harness targets amd64 only; use win64-mingw or win64-cross")
endif()

add_executable(rospinyin-tip-harness
    main.cpp
    harness_log.cpp
    imm32_watch.cpp
    tsf_probe.cpp)

# tip/ is included so the probe reads the frozen CLSID from the same header the
# product registers (guids.hpp); nothing else from tip/ is reachable from here.
target_include_directories(rospinyin-tip-harness PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}"
    "${PROJECT_SOURCE_DIR}/tip")

# imm32 for ImmGetContext/ImmGetCompositionString, msctf for the TSF probe,
# psapi for EnumProcessModules, ole32 for CoInitializeEx, user32/gdi32 for the
# window and the EDIT control, advapi32 for the registry reads of --dump-env.
target_link_libraries(rospinyin-tip-harness PRIVATE
    user32 gdi32 imm32 msctf ole32 psapi advapi32 uuid)

if(NOT MSVC)
    # GUI subsystem + wWinMain: -municode gives the wide command line (guest
    # paths are wide), -mwindows selects wWinMainCRTStartup. Without the pair
    # the console startup code would look for wmain and never reach our entry.
    target_link_options(rospinyin-tip-harness PRIVATE -municode -mwindows)
endif()

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(rospinyin-tip-harness PRIVATE -Wall -Wextra)
endif()

rospinyin_static_runtime(rospinyin-tip-harness CXX)
rospinyin_reproducible_pe(rospinyin-tip-harness CXX)

set_target_properties(rospinyin-tip-harness PROPERTIES
    SUFFIX ".exe"
    OUTPUT_NAME "rospinyin-tip-harness")
