#!/usr/bin/env bash
set -euo pipefail

SFX_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$SFX_DIR/../.." && pwd)"
LAUNCHER_EXE="${1:-$ROOT/shared/shell/src-tauri/target/x86_64-pc-windows-gnu/release/all-craft-launcher.exe}"
LOADER_DLL="${2:-$ROOT/shared/shell/src-tauri/target/x86_64-pc-windows-gnu/release/WebView2Loader.dll}"
OUTPUT="${3:-$ROOT/All craft launcher-Windows/dist/all-craft-launcher.exe}"
ICON="$ROOT/shared/shell/src-tauri/icons/icon.ico"

if [ ! -f "$LAUNCHER_EXE" ] || [ ! -f "$LOADER_DLL" ]; then
  printf 'Missing Windows payload: %s or %s\n' "$LAUNCHER_EXE" "$LOADER_DLL"
  exit 1
fi
if ! command -v x86_64-w64-mingw32-gcc-posix >/dev/null 2>&1 || ! command -v x86_64-w64-mingw32-windres >/dev/null 2>&1; then
  printf '%s\n' 'Missing MinGW cross compiler or windres.'
  exit 1
fi

STAGE="$(mktemp -d)"
trap 'rm -rf "$STAGE"' EXIT
cp "$SFX_DIR/main.c" "$SFX_DIR/acl-sfx.rc" "$SFX_DIR/acl-sfx.manifest" "$ICON" "$STAGE/"
mv "$STAGE/icon.ico" "$STAGE/icon.ico" 2>/dev/null || true
(
  cd "$STAGE"
  x86_64-w64-mingw32-windres -O coff -i acl-sfx.rc -o acl-sfx.res.o
  x86_64-w64-mingw32-gcc-posix -finput-charset=UTF-8 -Os -s -mwindows -static -o acl-sfx-stub.exe main.c acl-sfx.res.o -lshell32 -luser32 -ladvapi32
)
mkdir -p "$(dirname "$OUTPUT")"
node "$ROOT/scripts/pack-windows-sfx.mjs" "$STAGE/acl-sfx-stub.exe" "$LAUNCHER_EXE" "$LOADER_DLL" "$OUTPUT"
