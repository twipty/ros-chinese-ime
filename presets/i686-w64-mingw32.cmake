# RosPinyin - ReactOS i686 cross toolchain
# SPDX-License-Identifier: MIT
#
# Companion to x86_64-w64-mingw32.cmake. The win32-cross preset needs a
# checked-in file for the same reason: a clean clone must be able to reproduce
# the ReactOS .ime and the 32-bit ginject without an undocumented shell.
#
# The local toolchain in this workspace ships only the -posix variants of gcc
# and g++, so the suffix is applied by default and can be overridden with
# ROSPINYIN_MINGW_SUFFIX="" when a distribution provides plain names.

set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_SYSTEM_PROCESSOR x86)

set(_rpy_mingw_suffix "${ROSPINYIN_MINGW_SUFFIX}")
if(NOT DEFINED ROSPINYIN_MINGW_SUFFIX)
    set(_rpy_mingw_suffix "-posix")
endif()

set(CMAKE_C_COMPILER   "i686-w64-mingw32-gcc${_rpy_mingw_suffix}")
set(CMAKE_CXX_COMPILER "i686-w64-mingw32-g++${_rpy_mingw_suffix}")
set(CMAKE_RC_COMPILER  "i686-w64-mingw32-windres")

# The compiler already knows its own sysroot; only point find_* at an explicit
# tree when the caller provides one (the local relocatable toolchain does).
if(DEFINED ROSPINYIN_MINGW_ROOT AND ROSPINYIN_MINGW_ROOT)
    set(CMAKE_FIND_ROOT_PATH "${ROSPINYIN_MINGW_ROOT}/usr/i686-w64-mingw32")
    set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
    set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
    set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
    set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
endif()
