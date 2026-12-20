# imfw — reusable IMM32 input-method framework for ReactOS
# SPDX-License-Identifier: MIT
#
# Host-independent core: the engine contract, the generic code table (dat
# reader), candidate paging and the build identifier. No Windows headers,
# so Linux CI builds and unit-tests it directly.

# Platform-neutral core. A1 kept it out of the Haiku build (the empty probe
# linked no core); A2 wires the engine in, so imfw-engine is built for every
# target again. It contains no OS headers, so --target=haiku compiles it as
# long as the Haiku sysroot C++ headers are present (A4 supplies them).
add_library(imfw-engine STATIC
    src/engine.cpp
    src/code_table.cpp
    src/candidate_pager.cpp
    src/emit_text.cpp
    src/host_key.cpp
    src/key_route.cpp
    src/scheme_registry.cpp
    src/settings.cpp
    src/settings_store.cpp
    src/settings_ui.cpp
    src/toolbar_text.cpp
    src/utf8.cpp)

target_include_directories(imfw-engine PUBLIC
    "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>")
target_compile_features(imfw-engine PUBLIC cxx_std_17)

# The Windows half (imm32 host + UI windows) is two libraries of its own
# (X2-e1). Windows-only because it includes <windows.h>: the core above stays
# buildable and testable on Linux CI.
if(WIN32)
    # The Win32 UI library defines imfw::edit_settings(); compile the core's
    # no-dialog stub out so the two translation units cannot both define it.
    target_compile_definitions(imfw-engine PUBLIC IMFW_HAS_WIN32_UI)
    add_subdirectory(platform/win32)
elseif(HAIKU)
    # Haiku platform sources form a separate add-on target (not part of
    # imfw-engine). See platform/haiku/CMakeLists.txt.
    add_subdirectory(platform/haiku)
endif()
