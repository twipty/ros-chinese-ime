# RosXingMa - shape-code IME for ReactOS
# SPDX-License-Identifier: MIT
#
# Independent top-level project for the shape product line. Deliberately does
# NOT add_subdirectory from the root project and does NOT compile framework
# sources. The engine contract (framework/include/imfw/engine.hpp) is included
# read-only by ShapeSession; no framework file is modified. The .ime assembly,
# which links shared framework sources by relative path, arrives in P3.

cmake_minimum_required(VERSION 3.16)
project(rosxingma LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(roxingma-shape-table STATIC
    src/shape_table.cpp
)
target_include_directories(roxingma-shape-table PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)
target_compile_options(roxingma-shape-table PRIVATE -Wall -Wextra)

# Engine layer: implements the framework's imfw::Engine contract. The header
# is read-only; framework sources are still not compiled here.
add_library(roxingma-shape-session STATIC
    src/shape_session.cpp
)
target_include_directories(roxingma-shape-session PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${CMAKE_CURRENT_SOURCE_DIR}/../framework/include
)
target_link_libraries(roxingma-shape-session PUBLIC roxingma-shape-table)
target_compile_options(roxingma-shape-session PRIVATE -Wall -Wextra)

# libtableio: text table parsing + deterministic dat v2 writer (P2 closeout).
add_library(roxingma-table-io STATIC
    src/table_io.cpp
    src/dat_writer.cpp
)
target_include_directories(roxingma-table-io PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)
target_compile_options(roxingma-table-io PRIVATE -Wall -Wextra)

# Shared data-pack validation (pack.ini + SHA256SUMS + DataSha256). No Win32.
add_library(roxingma-data-pack STATIC
    src/data_pack.cpp
)
target_include_directories(roxingma-data-pack PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)
target_link_libraries(roxingma-data-pack PUBLIC roxingma-table-io)
target_compile_options(roxingma-data-pack PRIVATE -Wall -Wextra)

add_executable(mkdat-shape tools/mkdat-shape/mkdat_shape.cpp)
target_link_libraries(mkdat-shape PRIVATE roxingma-table-io)
target_compile_options(mkdat-shape PRIVATE -Wall -Wextra)

# P3 first cut: data layer + scheme. Framework headers stay read-only; only
# framework/include is on the include path, no framework source is compiled.
add_library(roxingma-shape-store STATIC
    src/shape_store.cpp
)
target_include_directories(roxingma-shape-store PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)
target_link_libraries(roxingma-shape-store PUBLIC roxingma-shape-table)
target_compile_options(roxingma-shape-store PRIVATE -Wall -Wextra)

# The IME needs the Windows data source; host tests building for Linux do not.
if(WIN32)
    target_sources(roxingma-shape-store PRIVATE src/table_source_win.cpp)
    target_link_libraries(roxingma-shape-store PRIVATE advapi32)
endif()

# Settings value-object serialization is a framework service. The shipped
# .ime gets it through imfw-engine-xm; host tests that link only the scheme
# need this separate single-TU library (no duplicate in the .ime link).
add_library(imfw-settings-xm STATIC
    ../framework/src/settings.cpp
    ../framework/src/settings_store.cpp)
target_include_directories(imfw-settings-xm PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/../framework/include)
target_compile_features(imfw-settings-xm PUBLIC cxx_std_17)

add_library(roxingma-shape-scheme STATIC
    src/shape_scheme.cpp
    src/settings_store.cpp
)
target_include_directories(roxingma-shape-scheme PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${CMAKE_CURRENT_SOURCE_DIR}/../framework/include
)
target_link_libraries(roxingma-shape-scheme PUBLIC
    roxingma-shape-store roxingma-shape-session)
target_compile_options(roxingma-shape-scheme PRIVATE -Wall -Wextra)

enable_testing()

add_executable(shape_table_test tests/shape_table_test.cpp)
target_link_libraries(shape_table_test PRIVATE roxingma-shape-table)
target_compile_options(shape_table_test PRIVATE -Wall -Wextra)
add_test(NAME shape_table_test COMMAND shape_table_test)

add_executable(shape_session_test tests/shape_session_test.cpp)
target_link_libraries(shape_session_test PRIVATE roxingma-shape-session)
target_compile_options(shape_session_test PRIVATE -Wall -Wextra)
add_test(NAME shape_session_test COMMAND shape_session_test)

add_executable(table_io_test tests/table_io_test.cpp)
target_link_libraries(table_io_test PRIVATE roxingma-table-io roxingma-shape-session)
target_compile_options(table_io_test PRIVATE -Wall -Wextra)
add_test(NAME table_io_test COMMAND table_io_test)

add_executable(scheme_store_test tests/scheme_store_test.cpp
    tests/settings_ui_stub.cpp)
target_link_libraries(scheme_store_test PRIVATE
    roxingma-shape-scheme roxingma-shape-store roxingma-table-io
    imfw-settings-xm)
target_compile_options(scheme_store_test PRIVATE -Wall -Wextra)
add_test(NAME scheme_store_test COMMAND scheme_store_test)

add_executable(scheme_contract_test tests/scheme_contract_test.cpp
    tests/settings_ui_stub.cpp)
target_link_libraries(scheme_contract_test PRIVATE
    roxingma-shape-scheme roxingma-shape-store roxingma-table-io
    imfw-settings-xm)
target_compile_options(scheme_contract_test PRIVATE -Wall -Wextra)
add_test(NAME scheme_contract_test COMMAND scheme_contract_test)

add_executable(installer_steps_test tests/installer_steps_test.cpp)
target_include_directories(installer_steps_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_compile_options(installer_steps_test PRIVATE -Wall -Wextra)
add_test(NAME installer_steps_test COMMAND installer_steps_test)

add_executable(install_gui_logic_test tests/install_gui_logic_test.cpp)
target_include_directories(install_gui_logic_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_compile_options(install_gui_logic_test PRIVATE -Wall -Wextra)
add_test(NAME install_gui_logic_test COMMAND install_gui_logic_test)

add_executable(table_registry_test tests/table_registry_test.cpp)
target_include_directories(table_registry_test PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_compile_options(table_registry_test PRIVATE -Wall -Wextra)
add_test(NAME table_registry_test COMMAND table_registry_test)

add_executable(data_pack_test tests/data_pack_test.cpp)
target_link_libraries(data_pack_test PRIVATE roxingma-data-pack)
target_compile_options(data_pack_test PRIVATE -Wall -Wextra)
add_test(NAME data_pack_test COMMAND data_pack_test)

# Python-side checks: deterministic dat generation + header validation.
# Python is optional at build time (CI can pass -DPython3_EXECUTABLE=...).
find_package(Python3 COMPONENTS Interpreter QUIET)
if(Python3_Interpreter_FOUND)
    add_test(NAME check_shape_dat_self_test
        COMMAND ${Python3_EXECUTABLE}
                ${CMAKE_CURRENT_SOURCE_DIR}/tools/check_shape_dat.py --self-test)
else()
    message(STATUS "Python3 not found on CMake PATH; check_shape_dat.py self-test "
                   "not registered. Pass -DPython3_EXECUTABLE=<path> to enable.")
endif()

# ---- rosxingma.ime assembly (P3) ----------------------------------------
# The framework is a read-only dependency: its sources are referenced by
# relative path and compiled into this independent project. Nothing under
# framework/, pinyin/, ime/ or the repository root is modified or copied.
if(WIN32)
    enable_language(RC)
    # UTF-8 strings in the .rc, and a preprocessor that works in shells where
    # windres' default popen() cannot find COMSPEC (measured on this host).
    set(CMAKE_RC_FLAGS "${CMAKE_RC_FLAGS} -c 65001 --use-temp-file")
    include(${CMAKE_CURRENT_SOURCE_DIR}/../cmake/StaticRuntime.cmake)

    add_library(imfw-engine-xm STATIC
        ../framework/src/candidate_pager.cpp
        ../framework/src/code_table.cpp
        ../framework/src/emit_text.cpp
        ../framework/src/engine.cpp
        ../framework/src/host_key.cpp
        ../framework/src/key_route.cpp
        ../framework/src/scheme_registry.cpp
        ../framework/src/settings.cpp
        ../framework/src/settings_store.cpp
        ../framework/src/settings_ui.cpp
        ../framework/src/toolbar_text.cpp
        ../framework/src/utf8.cpp
    )
    target_include_directories(imfw-engine-xm PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/../framework/include)
    # The Win32 UI library supplies imfw::edit_settings(); without this define
    # the core's no-dialog stub would collide with it at link time.
    target_compile_definitions(imfw-engine-xm PUBLIC IMFW_HAS_WIN32_UI)
    target_compile_features(imfw-engine-xm PUBLIC cxx_std_17)

    add_library(imfw-win32-imm32-xm STATIC
        ../framework/platform/win32/port_win32.cpp
        ../framework/platform/win32/imm32/dllmain.cpp
        ../framework/platform/win32/imm32/imm_entry.cpp
        ../framework/platform/win32/imm32/key_translate.cpp
        ../framework/platform/win32/imm32/result_string.cpp
        ../framework/platform/win32/imm32/trace_line.cpp
        ../framework/platform/win32/imm32/win32_host.cpp
        ../framework/platform/win32/imm32/ui_server.cpp
        ../framework/platform/win32/imm32/session_store.cpp
    )
    target_include_directories(imfw-win32-imm32-xm PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/../framework/platform/win32/imm32
        ${CMAKE_CURRENT_SOURCE_DIR}/../framework/include)
    target_link_libraries(imfw-win32-imm32-xm PUBLIC imfw-engine-xm imm32 user32)
    target_compile_features(imfw-win32-imm32-xm PUBLIC cxx_std_17)

    add_library(imfw-win32-ui-xm STATIC
        ../framework/platform/win32/ui/ime_ui.cpp
        ../framework/platform/win32/ui/ui_instance.cpp
        ../framework/platform/win32/ui/ui_window.cpp
        ../framework/platform/win32/ui/composition_window.cpp
        ../framework/platform/win32/ui/candidate_window.cpp
        ../framework/platform/win32/ui/toolbar.cpp
        ../framework/platform/win32/ui/toolbar_window.cpp
        ../framework/platform/win32/ui/soft_keyboard.cpp
        ../framework/platform/win32/ui/settings_dialog.cpp
        ../framework/platform/win32/ui/settings_dialog_win.cpp
    )
    target_include_directories(imfw-win32-ui-xm PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/../framework/platform/win32/ui)
    target_include_directories(imfw-win32-ui-xm PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/../framework/platform/win32/imm32)
    target_link_libraries(imfw-win32-ui-xm PUBLIC gdi32 user32)
    target_compile_features(imfw-win32-ui-xm PUBLIC cxx_std_17)

    # Declared twice on purpose: the two static libraries are mutually
    # dependent, and CMake repeats a component for a static-library cycle.
    target_link_libraries(imfw-win32-imm32-xm PUBLIC imfw-win32-ui-xm)
    target_link_libraries(imfw-win32-ui-xm PUBLIC imfw-win32-imm32-xm)

    add_library(rosxingma-ime SHARED
        ime/scheme_reg.cpp
        host/settings_store_win.cpp
        ime/rosxingma.def
        ime/rosxingma_res.rc
    )
    # windres emits no dependency for version.h or the ICON path in the .rc.
    # Without these, bumping version.h leaves the old FILEVERSION and swapping
    # ime/rosxingma.ico (from ico/rosxingma.ico, see docs/icos/README.md)
    # silently keeps the old tray badge until a full rebuild. Mirror the
    # pinyin side (ime/CMakeLists.txt).
    set_source_files_properties(ime/rosxingma_res.rc PROPERTIES
        OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/ime/version.h;${CMAKE_CURRENT_SOURCE_DIR}/ime/rosxingma.ico")
    target_include_directories(rosxingma-ime PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/ime
        ${CMAKE_CURRENT_SOURCE_DIR}/include
        ${CMAKE_CURRENT_SOURCE_DIR}/../framework/include)
    target_link_libraries(rosxingma-ime PRIVATE
        roxingma-shape-scheme
        roxingma-shape-store
        "-Wl,--whole-archive" imfw-win32-imm32-xm "-Wl,--no-whole-archive"
        imfw-win32-ui-xm
    )
    set_target_properties(rosxingma-ime PROPERTIES
        PREFIX ""
        SUFFIX ""
        OUTPUT_NAME "rosxingma.ime")
    rospinyin_static_runtime(rosxingma-ime CXX)
    rospinyin_reproducible_pe(rosxingma-ime CXX)

    # Self-contained CLI installer: no scheme/engine dependency, only the
    # Win32 APIs it needs for files, registry, layout registration and links.
    add_executable(install-rosxingma tools/install/install.cpp)
    # DEF-011: shared RoseSymbol cleanup header (metadata only). This project
    # is top-level, so the repo root is one level up rather than
    # PROJECT_SOURCE_DIR.
    target_include_directories(install-rosxingma PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/include
        ${CMAKE_CURRENT_SOURCE_DIR}/../framework/include
        ${CMAKE_CURRENT_SOURCE_DIR}/../tools/shared)
    target_link_libraries(install-rosxingma PRIVATE
        advapi32 imm32 shell32 ole32 uuid)
    rospinyin_static_runtime(install-rosxingma CXX)
    rospinyin_reproducible_pe(install-rosxingma CXX)
    if(NOT MSVC)
        target_link_options(install-rosxingma PRIVATE -municode)
    endif()

    # P4: one registry backend shared by both configuration tools.
    add_library(roxingma-table-registry STATIC src/table_registry_win.cpp)
    target_include_directories(roxingma-table-registry PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include)
    target_link_libraries(roxingma-table-registry PUBLIC advapi32 shell32)

    # CLI: registry-backed table management, console subsystem.
    add_executable(rosxingma-table tools/table-config/main_cli.cpp)
    target_include_directories(rosxingma-table PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/include
        ${CMAKE_CURRENT_SOURCE_DIR}/tools/install-gui)
    target_link_libraries(rosxingma-table PRIVATE
        roxingma-data-pack roxingma-table-io roxingma-shape-table
        roxingma-table-registry)
    target_compile_options(rosxingma-table PRIVATE -Wall -Wextra)
    rospinyin_static_runtime(rosxingma-table CXX)
    rospinyin_reproducible_pe(rosxingma-table CXX)
    if(NOT MSVC)
        target_link_options(rosxingma-table PRIVATE -municode)
    endif()

    # GUI: reads the same registry backend; every write goes through the CLI.
    add_executable(rosxingma-config WIN32 tools/table-config/main_gui.cpp)
    target_include_directories(rosxingma-config PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/include
        ${CMAKE_CURRENT_SOURCE_DIR}/tools/table-config)
    target_link_libraries(rosxingma-config PRIVATE
        roxingma-table-registry comdlg32 user32 gdi32)
    target_compile_options(rosxingma-config PRIVATE -Wall -Wextra)
    rospinyin_static_runtime(rosxingma-config CXX)
    rospinyin_reproducible_pe(rosxingma-config CXX)
    if(NOT MSVC)
        target_link_options(rosxingma-config PRIVATE -municode)
    endif()

    # Self-contained GUI shell: generate RCDATA from the four built binaries.
    set(GUI_PAYLOAD_DIR ${CMAKE_CURRENT_BINARY_DIR}/gui_payload)
    add_custom_command(
        OUTPUT ${GUI_PAYLOAD_DIR}/payload_blob.hpp
               ${GUI_PAYLOAD_DIR}/gui_res.rc
        COMMAND ${Python3_EXECUTABLE}
                ${CMAKE_CURRENT_SOURCE_DIR}/tools/install-gui/pack_payload.py
                --ime ${CMAKE_CURRENT_BINARY_DIR}/rosxingma.ime
                --cli ${CMAKE_CURRENT_BINARY_DIR}/install-rosxingma.exe
                --table-cli ${CMAKE_CURRENT_BINARY_DIR}/rosxingma-table.exe
                --config ${CMAKE_CURRENT_BINARY_DIR}/rosxingma-config.exe
                --out ${GUI_PAYLOAD_DIR}
        DEPENDS ${CMAKE_CURRENT_BINARY_DIR}/rosxingma.ime
                ${CMAKE_CURRENT_BINARY_DIR}/install-rosxingma.exe
                ${CMAKE_CURRENT_BINARY_DIR}/rosxingma-table.exe
                ${CMAKE_CURRENT_BINARY_DIR}/rosxingma-config.exe
                ${CMAKE_CURRENT_SOURCE_DIR}/tools/install-gui/pack_payload.py
        VERBATIM
        COMMENT "Embedding installer payloads as RCDATA")
    set_source_files_properties(${GUI_PAYLOAD_DIR}/gui_res.rc PROPERTIES
        OBJECT_DEPENDS ${GUI_PAYLOAD_DIR}/payload_blob.hpp)
    add_executable(setup-rosxingma WIN32
        tools/install-gui/gui.cpp
        ${GUI_PAYLOAD_DIR}/gui_res.rc)
    target_include_directories(setup-rosxingma PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/include
        ${CMAKE_CURRENT_SOURCE_DIR}/tools/install-gui
        ${CMAKE_CURRENT_SOURCE_DIR}/../framework/include
        ${CMAKE_CURRENT_SOURCE_DIR}/../tools/shared
        ${GUI_PAYLOAD_DIR})
    target_link_libraries(setup-rosxingma PRIVATE
        user32 gdi32 advapi32 shell32 ole32 uuid urlmon)
    target_compile_options(setup-rosxingma PRIVATE -Wall -Wextra)
    # VM acceptance builds point the optional 86 download at a local HTTP
    # server. The source default remains the public release asset.
    if(ROSXINGMA_PACK86_ZIP_URL)
        string(REPLACE "\\" "\\\\" _pack_url_escaped "${ROSXINGMA_PACK86_ZIP_URL}")
        target_compile_definitions(setup-rosxingma PRIVATE
            "ROSXINGMA_PACK86_ZIP_URL_OVERRIDE=L\"${_pack_url_escaped}\"")
    endif()
    # 0.0.17: same-directory pack whitelist. Semicolons are escaped so a
    # multi-hash CMake list reaches the compiler as one wide string literal.
    if(ROSXINGMA_PACK86_SHA256)
        string(REPLACE ";" "\\;" _pack_sha_escaped "${ROSXINGMA_PACK86_SHA256}")
        target_compile_definitions(setup-rosxingma PRIVATE
            "ROSXINGMA_PACK86_SHA256_W=L\"${_pack_sha_escaped}\"")
    endif()
    rospinyin_static_runtime(setup-rosxingma CXX)
    rospinyin_reproducible_pe(setup-rosxingma CXX)
    if(NOT MSVC)
        target_link_options(setup-rosxingma PRIVATE -municode)
    endif()
endif()
