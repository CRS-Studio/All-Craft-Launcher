#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
export ACL_DEPS_ROOT="${ACL_DEPS_ROOT:-$HOME/opt/acl-yilai}"
BUILD_TYPE="${BUILD_TYPE:-Release}"

cmake -S "$ROOT/shared/core" -B "$ROOT/shared/core/build/windows" -G Ninja -DCMAKE_BUILD_TYPE="$BUILD_TYPE" -DCMAKE_TOOLCHAIN_FILE="$ROOT/cmake/toolchains/mingw-w64.cmake"
cmake --build "$ROOT/shared/core/build/windows" -j "${JOBS:-2}"

if [ -n "${ACL_WINE_BIN:-}" ]; then
  export WINEPREFIX="${WINEPREFIX:-$ACL_DEPS_ROOT/wineprefix}"
  export WINEDEBUG="${WINEDEBUG:--all}"
  "$ACL_WINE_BIN" "$ROOT/shared/core/build/windows/acl_core_tests.exe" --gtest_brief=1
  "$ACL_WINE_BIN" "$ROOT/shared/core/build/windows/acl_core_smoke.exe" 'C:\works\acl-root'
fi