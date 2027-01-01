#!/usr/bin/env bash
set -euo pipefail

PLATFORM_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
ROOT="$(cd "$PLATFORM_DIR/.." && pwd)"
ARCH="$(uname -m)"

if [ "$(uname -s)" != "Linux" ]; then
  printf '%s\n' "package-release.sh must run on Linux."
  exit 1
fi
if [ "$ARCH" != "x86_64" ]; then
  printf 'Linux release targets x86_64; current machine is %s.\n' "$ARCH"
  exit 1
fi

export PATH="$HOME/.cargo/bin:$HOME/.local/bin:$PATH"
for tool in pnpm cargo rustc cmake; do
  if ! command -v "$tool" >/dev/null 2>&1; then
    printf 'Required tool is missing: %s\n' "$tool"
    exit 1
  fi
done
if ! command -v pkg-config >/dev/null 2>&1; then
  printf '%s\n' "pkg-config is required for the Tauri Linux build."
  exit 1
fi
for pkg in webkit2gtk-4.1 gtk+-3.0; do
  if ! pkg-config --exists "$pkg"; then
    printf 'Missing system development package for %s. Install the Tauri Linux prerequisites first.\n' "$pkg"
    exit 1
  fi
done

bash "$PLATFORM_DIR/scripts/build-core.sh"

(
  cd "$ROOT/shared/ui"
  pnpm install --frozen-lockfile
  pnpm build
)

(
  cd "$ROOT/shared/shell"
  pnpm install --frozen-lockfile
  rm -f "$ROOT/shared/shell/src-tauri/target/release/all-craft-launcher"
  pnpm tauri build --no-binary-patching --bundles deb,appimage --config '{"build":{"devUrl":null},"app":{"security":{"devCsp":null}}}'
)

RELEASE_DIR="$PLATFORM_DIR/release/linux-x64"
TARGET_DIR="$ROOT/shared/shell/src-tauri/target/release"
BIN="$TARGET_DIR/all-craft-launcher"
if [ ! -x "$BIN" ]; then
  printf 'Release executable is missing: %s\n' "$BIN"
  exit 1
fi
DEB="$(find "$TARGET_DIR/bundle/deb" -maxdepth 1 -type f -name '*.deb' 2>/dev/null | head -n 1)"
APPIMAGE="$(find "$TARGET_DIR/bundle/appimage" -maxdepth 1 -type f -name '*.AppImage' 2>/dev/null | head -n 1)"
if [ -z "$DEB" ] || [ -z "$APPIMAGE" ]; then
  printf '%s\n' "Tauri bundle output is incomplete (deb or AppImage missing)."
  exit 1
fi
VERSION="$(sed -n 's/^[[:space:]]*"version":[[:space:]]*"\([^"]*\)".*/\1/p' "$ROOT/shared/shell/src-tauri/tauri.conf.json" | head -n 1)"
if [ -z "$VERSION" ]; then
  printf '%s\n' "Unable to read application version from tauri.conf.json."
  exit 1
fi
DEB_DEST="all-craft-launcher_${VERSION}_amd64.deb"
APPIMAGE_DEST="all-craft-launcher_${VERSION}_amd64.AppImage"

rm -rf "$RELEASE_DIR"
mkdir -p "$RELEASE_DIR"
install -m 0755 "$BIN" "$RELEASE_DIR/all-craft-launcher"
install -m 0644 "$DEB" "$RELEASE_DIR/$DEB_DEST"
install -m 0755 "$APPIMAGE" "$RELEASE_DIR/$APPIMAGE_DEST"

(
  cd "$RELEASE_DIR"
  sha256sum all-craft-launcher "$DEB_DEST" "$APPIMAGE_DEST" > SHA256SUMS.txt
)
printf 'Linux release files written to %s\n' "$RELEASE_DIR"