# imfw — reusable input-method framework for RosPinyin
# SPDX-License-Identifier: MIT
# See LICENSE and NOTICE.txt at the repository root.
#
# A1-4 / A2: the Haiku half of the framework. Symmetric to platform/win32/ but
# a different product form: the deliverable is an input_server add-on (a shared
# object dropped into input_server/methods/), not a .ime DLL.
#
# A1 was an empty probe (no core). A2 wires the engine in: the add-on now links
# imfw-engine (portable key policy) + rospinyin-engine (scheme + data), so a
# pinyin keystroke produces a composition sent via B_INPUT_METHOD_CHANGED.
# port() is still the single non-inline symbol, provided by port_haiku.cpp.
#
# The Haiku SDK is external: CMake finds it via ROSPINYIN_HAIKU_HOME (set by
# presets/haiku-x86_64.cmake). If the SDK is absent the target is not built and
# the Win32 product build is unaffected -- Haiku is a separate preset.

add_library(rospinyin-haiku-addon MODULE
    ime_addon.cpp
    key_translate_haiku.cpp
    port_haiku.cpp
    haiku_host.cpp
    session_store_haiku.cpp)

target_include_directories(rospinyin-haiku-addon PRIVATE
    "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>"
    "${ROSPINYIN_HAIKU_HOME}/headers"
    "${PROJECT_SOURCE_DIR}/framework/include")

target_compile_features(rospinyin-haiku-addon PRIVATE cxx_std_17)

# An input_server add-on is loaded by name from input_server/methods/ and needs
# no "lib" prefix. Keep the output name stable regardless of CMake's platform
# defaults (which clang --target=haiku may infer from the *host*, MinGW).
set_target_properties(rospinyin-haiku-addon PROPERTIES
    PREFIX ""
    OUTPUT_NAME "rospinyin"
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/input_server/methods")

# A2: link the portable engine + the pinyin scheme. These are the SAME two
# libraries Win32/.ime links (rospinyin-engine PUBLIC imfw-engine), so the Haiku
# add-on runs the identical key policy and data path -- only the Host adapter
# and the session store differ. scheme_factory() is defined in ime_addon.cpp
# (the Haiku assembly glue, mirror of ime/scheme_reg.cpp).
target_link_libraries(rospinyin-haiku-addon PRIVATE
    imfw-engine
    rospinyin-engine)

# Link against the Haiku C++ runtime that provides BInputServerMethod/BLocker.
# A full link needs the Haiku sysroot runtime libs (A4); syntax/object builds
# work with headers alone and this stays OFF for those.
if(ROSPINYIN_HAIKU_LINK_RUNTIME)
    target_link_directories(rospinyin-haiku-addon PRIVATE
        "${ROSPINYIN_HAIKU_HOME}/lib")
    target_link_libraries(rospinyin-haiku-addon PRIVATE be root)
endif()
