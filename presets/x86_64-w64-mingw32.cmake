# RosPinyin - LiberNT x86_64 cross toolchain
# SPDX-License-Identifier: MIT
#
# A4: the i686 cross preset has always depended on an external toolchain file
# that was never committed, so a clean clone could not reproduce it. This one
# is checked in: point ROSPINYIN_MINGW64_TOOLCHAIN at this file and use the
# win64-cross configure preset. The mingw-w64 x86_64 toolchain must be on PATH
# (Debian/Ubuntu: gcc-mingw-w64-x86-64, g++-mingw-w64-x86-64,
# binutils-mingw-w64-x86-64). Nothing here changes the i686 ReactOS build.

set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_SYSTEM_PROCESSOR AMD64)

set(CMAKE_C_COMPILER   x86_64-w64-mingw32-gcc)
set(CMAKE_CXX_COMPILER x86_64-w64-mingw32-g++)
set(CMAKE_RC_COMPILER  x86_64-w64-mingw32-windres)

# Some distributions only ship the -posix variants. Set
# ROSPINYIN_MINGW64_SUFFIX=-posix in that case.
set(_rpy_mingw64_suffix "${ROSPINYIN_MINGW64_SUFFIX}")
if(_rpy_mingw64_suffix)
    set(CMAKE_C_COMPILER   "${CMAKE_C_COMPILER}${_rpy_mingw64_suffix}")
    set(CMAKE_CXX_COMPILER "${CMAKE_CXX_COMPILER}${_rpy_mingw64_suffix}")
    set(CMAKE_RC_COMPILER  "${CMAKE_RC_COMPILER}${_rpy_mingw64_suffix}")
endif()

set(CMAKE_FIND_ROOT_PATH /usr/x86_64-w64-mingw32)
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
