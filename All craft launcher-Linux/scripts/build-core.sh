#!/usr/bin/env bash
set -euo pipefail

PLATFORM_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
ROOT="$(cd "$PLATFORM_DIR/.." && pwd)"
export ACL_DEPS_ROOT="${ACL_DEPS_ROOT:-$HOME/opt/acl-yilai}"
BUILD_TYPE="${BUILD_TYPE:-Release}"
BUILD_DIR="${ACL_LINUX_CORE_BUILD_DIR:-$ROOT/shared/core/build/linux}"

if [ "$(uname -s)" != "Linux" ]; then
  printf '%s\n' "Linux core build must run on Linux."
  exit 1
fi
if [ "$(uname -m)" != "x86_64" ]; then
  printf '%s\n' "Linux release is built for x86_64; current machine is $(uname -m)."
  exit 1
fi
if ! command -v cmake >/dev/null 2>&1; then
  printf '%s\n' "cmake was not found. Install CMake first."
  exit 1
fi
if [ -z "${CMAKE_GENERATOR:-}" ]; then
  if command -v ninja >/dev/null 2>&1; then
    CMAKE_GENERATOR="Ninja"
  else
    CMAKE_GENERATOR="Unix Makefiles"
  fi
fi
test -f "$PLATFORM_DIR/runtime-manifest.json"

cmake -S "$ROOT/shared/core" -B "$BUILD_DIR" -G "$CMAKE_GENERATOR" -DCMAKE_BUILD_TYPE="$BUILD_TYPE"
cmake --build "$BUILD_DIR" -j "${JOBS:-$(nproc)}"
ctest --test-dir "$BUILD_DIR" --output-on-failure
printf '%s\n' "Linux BedrockOnLinux backend ready"