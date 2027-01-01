#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
export ACL_DEPS_ROOT="${ACL_DEPS_ROOT:-$HOME/opt/acl-yilai}"
BUILD_TYPE="${BUILD_TYPE:-Release}"
BUILD_DIR="${ACL_LINUX_CORE_BUILD_DIR:-$ROOT/shared/core/build/linux}"

if [ -z "${CMAKE_GENERATOR:-}" ]; then
  if command -v ninja >/dev/null 2>&1; then
    CMAKE_GENERATOR="Ninja"
  else
    CMAKE_GENERATOR="Unix Makefiles"
  fi
fi

cmake -S "$ROOT/shared/core" -B "$BUILD_DIR" -G "$CMAKE_GENERATOR" -DCMAKE_BUILD_TYPE="$BUILD_TYPE"
cmake --build "$BUILD_DIR" -j "${JOBS:-$(nproc)}"
ctest --test-dir "$BUILD_DIR" --output-on-failure