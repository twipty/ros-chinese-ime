# RosPinyin guest injection service - test infrastructure, never shipped.
# SPDX-License-Identifier: MIT
#
# Built for both test-guest families:
#   amd64  LiberNT / Win11   -> win64-cross (build-cross64)
#   i686   ReactOS 0.4.16    -> win32-cross (build-cross)
# The option is off in product presets, so a shipped package cannot include
# this control channel by accident.

add_executable(ginject ginject.cpp)

# user32: SendInput / windows / metrics. gdi32: pulled in by user32 on some
# MinGW distributions. ws2_32: the control channel. No ole32/psapi/imm32:
# this tool must not load or touch the input method stack it is used to test.
target_link_libraries(ginject PRIVATE user32 gdi32 ws2_32)

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(ginject PRIVATE -Wall -Wextra -std=c++17)
    # GUI subsystem: starting the service must not create a console window
    # that steals focus from the application under test. Use --log for traces.
    target_link_options(ginject PRIVATE -mwindows)
endif()

rospinyin_static_runtime(ginject CXX)
rospinyin_reproducible_pe(ginject CXX)

set_target_properties(ginject PROPERTIES
    SUFFIX ".exe"
    OUTPUT_NAME "ginject")
