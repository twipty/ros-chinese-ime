# RosPinyin - Haiku arm64 cross toolchain (A1 empty add-on probe)
# SPDX-License-Identifier: MIT
#
# Companion to the `haiku-arm64` configure preset. Point
# ROSPINYIN_HAIKU_TOOLCHAIN at this file. CMAKE_SYSTEM_NAME=Haiku makes CMake
# define HAIKU=TRUE, which selects the add-on target in framework/CMakeLists.txt.
#
# A1 needs only syntax/object compilation of three cpp files. clang's built-in
# aarch64-unknown-haiku target plus the Haiku SDK headers (ROSPINYIN_HAIKU_HOME)
# are enough; a full link against libbe/root is gated behind
# ROSPINYIN_HAIKU_LINK_RUNTIME and arrives with a complete SDK in A2/A4.

set(CMAKE_SYSTEM_NAME Haiku)
set(CMAKE_SYSTEM_PROCESSOR aarch64)

set(CMAKE_C_COMPILER   clang)
set(CMAKE_CXX_COMPILER clang++)
set(CMAKE_C_FLAGS   "--target=aarch64-unknown-haiku ${CMAKE_C_FLAGS}")
set(CMAKE_CXX_FLAGS "--target=aarch64-unknown-haiku ${CMAKE_CXX_FLAGS}")

# A1 is a syntax/object-only probe: there is no Haiku linker on this host, so
# CMake's compiler check must not try to link a test executable.
set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)

if(DEFINED ROSPINYIN_HAIKU_HOME AND ROSPINYIN_HAIKU_HOME)
    set(CMAKE_FIND_ROOT_PATH "${ROSPINYIN_HAIKU_HOME}")
endif()
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)

set(ROSPINYIN_HAIKU_LINK_RUNTIME OFF CACHE BOOL
    "Link the add-on against Haiku libbe/root (needs a full SDK)" FORCE)
