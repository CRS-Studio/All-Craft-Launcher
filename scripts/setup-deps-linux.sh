#!/usr/bin/env bash
set -euo pipefail

DEPS_ROOT="${ACL_DEPS_ROOT:-$HOME/opt/acl-yilai}"
mkdir -p "$DEPS_ROOT/nlohmann/include/nlohmann"

if [ ! -f "$DEPS_ROOT/nlohmann/include/nlohmann/json.hpp" ]; then
  curl -fsSL --retry 3 https://github.com/nlohmann/json/releases/download/v3.11.3/json.hpp -o "$DEPS_ROOT/nlohmann/include/nlohmann/json.hpp"
fi

if [ ! -f "$DEPS_ROOT/googletest/CMakeLists.txt" ]; then
  mkdir -p "$DEPS_ROOT/googletest"
  curl -fsSL --retry 3 https://github.com/google/googletest/archive/refs/tags/v1.14.0.tar.gz -o "$DEPS_ROOT/googletest/v1.14.0.tar.gz"
  tar -xzf "$DEPS_ROOT/googletest/v1.14.0.tar.gz" -C "$DEPS_ROOT/googletest" --strip-components=1
  rm -f "$DEPS_ROOT/googletest/v1.14.0.tar.gz"
fi

printf 'ACL dependencies ready at %s\n' "$DEPS_ROOT"