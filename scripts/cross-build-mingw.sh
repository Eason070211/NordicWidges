#!/usr/bin/env bash
# ---------------------------------------------------------------------------
# Nordic Widgets - cross-compile verification build on Linux (MinGW-w64 GCC).
#
# This is NOT the official build. It exists so the complete source tree can be
# compiled and linked into a real Windows x64 PE executable on a machine without
# Windows/MSVC (compile-error checking + runnable binary for manual Windows tests).
# The official target is MSVC on Windows: see scripts/build-release.bat.
#
# Requirements:
#   * MinGW-w64 cross toolchain with C++20 support, e.g. on Debian/Ubuntu:
#       apt install g++-mingw-w64-x86-64-posix binutils-mingw-w64-x86-64
#   * CMake >= 3.20
#
# Usage:
#   scripts/cross-build-mingw.sh [mingw-prefix]
#   mingw-prefix defaults to /usr  (binaries at <prefix>/bin/x86_64-w64-mingw32-g++-posix)
# ---------------------------------------------------------------------------
set -euo pipefail

cd "$(dirname "$0")/.."
PREFIX="${1:-/usr}"
BUILD_DIR="${NW_BUILD_DIR:-build-mingw}"

cmake -S . -B "$BUILD_DIR" \
    -DCMAKE_TOOLCHAIN_FILE=scripts/toolchains/mingw-w64-linux.cmake \
    -DNW_MINGW_PREFIX="$PREFIX" \
    -DCMAKE_BUILD_TYPE=Release \
    -DNW_BUILD_TESTS=ON

cmake --build "$BUILD_DIR" -j"$(nproc 2>/dev/null || echo 4)"

echo
echo "Built: $BUILD_DIR/NordicWidgets.exe"
file "$BUILD_DIR/NordicWidgets.exe" || true

# Host-side logic tests are plain C++ (no Windows API) - run them with the host compiler.
if command -v g++ >/dev/null 2>&1; then
    echo
    echo "Running host-side logic tests with the native compiler ..."
    g++ -std=c++20 -O2 -I src -I src/core tests/test_logic.cpp src/core/Json.cpp -o "$BUILD_DIR/test_logic"
    "$BUILD_DIR/test_logic"
fi
