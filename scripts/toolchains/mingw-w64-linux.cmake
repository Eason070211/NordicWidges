# Toolchain file: cross-compile NordicWidgets on Linux with MinGW-w64 (GCC).
#
# NOTE: This is only a compile/link verification path for machines without Windows.
# The official build target is MSVC on Windows (see README.md); behaviour that depends on
# Explorer's desktop window hierarchy, OLE drag and drop from the desktop and tray icon
# handling can only be verified on a real Windows machine.
#
# Usage:
#   cmake -S . -B build-mingw -DCMAKE_TOOLCHAIN_FILE=scripts/toolchains/mingw-w64-linux.cmake \
#         -DNW_MINGW_PREFIX=/usr
#   cmake --build build-mingw -j

set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_SYSTEM_PROCESSOR x86_64)

if(NOT DEFINED NW_MINGW_PREFIX)
  set(NW_MINGW_PREFIX "/usr")
endif()

set(CMAKE_C_COMPILER "${NW_MINGW_PREFIX}/bin/x86_64-w64-mingw32-gcc-posix")
set(CMAKE_CXX_COMPILER "${NW_MINGW_PREFIX}/bin/x86_64-w64-mingw32-g++-posix")
set(CMAKE_RC_COMPILER "${NW_MINGW_PREFIX}/bin/x86_64-w64-mingw32-windres")

set(CMAKE_FIND_ROOT_PATH "${NW_MINGW_PREFIX}/${CMAKE_SYSTEM_PROCESSOR}-w64-mingw32")
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
