# RosPinyin - Haiku x86_64 cross toolchain (A1 empty add-on probe)
# SPDX-License-Identifier: MIT
#
# Companion to the `haiku-x86_64` configure preset. Point
# ROSPINYIN_HAIKU_TOOLCHAIN at this file. CMAKE_SYSTEM_NAME=Haiku makes CMake
# define HAIKU=TRUE, which selects the add-on target in framework/CMakeLists.txt
# and the Haiku platform sources under framework/platform/haiku/.
#
# A1 needs only syntax/object compilation of three cpp files. clang's built-in
# x86_64-unknown-haiku target plus the Haiku SDK headers (ROSPINYIN_HAIKU_HOME)
# are enough; a full link against libbe/root is gated behind
# ROSPINYIN_HAIKU_LINK_RUNTIME and arrives with a complete SDK in A2/A4.
#
# ROSPINYIN_HAIKU_HOME must point at a tree with headers/ (the Haiku SDK
# headers). On this Windows workspace it is a local fetch; on CI/Linux it is a
# cross-sdk checkout. Win32 product builds never load this file.

set(CMAKE_SYSTEM_NAME Haiku)
set(CMAKE_SYSTEM_PROCESSOR x86_64)

# clang (any host: MinGW-w64, MSYS2, or Linux) targeting Haiku. The --target
# flag is the part that matters; CMAKE_CXX_COMPILER may be clang++ on all hosts.
set(CMAKE_C_COMPILER   clang)
set(CMAKE_CXX_COMPILER clang++)
set(CMAKE_C_FLAGS   "--target=x86_64-unknown-haiku ${CMAKE_C_FLAGS}")
set(CMAKE_CXX_FLAGS "--target=x86_64-unknown-haiku ${CMAKE_CXX_FLAGS}")

# A1 is a syntax/object-only probe: there is no Haiku linker on this host, so
# CMake's compiler check must not try to link a test executable. Compile-only
# checks let configure() succeed with just clang + headers.
set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)

# Haiku SDK root: headers/ plus (later) lib/. Supplied by the preset caller.
if(DEFINED ROSPINYIN_HAIKU_HOME AND ROSPINYIN_HAIKU_HOME)
    set(CMAKE_FIND_ROOT_PATH "${ROSPINYIN_HAIKU_HOME}")
endif()
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)

# A1: compile-only. No sysroot link, no runtime libs yet.
set(ROSPINYIN_HAIKU_LINK_RUNTIME OFF CACHE BOOL
    "Link the add-on against Haiku libbe/root (needs a full SDK)" FORCE)
