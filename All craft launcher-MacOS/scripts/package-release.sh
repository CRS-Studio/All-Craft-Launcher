#!/usr/bin/env bash
set -euo pipefail

PLATFORM_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
ROOT="$(cd "$PLATFORM_DIR/.." && pwd)"

if [ "$(uname -s)" != "Darwin" ]; then
  printf '%s\n' "package-release.sh must run on macOS."
  exit 1
fi

ARCH="$(uname -m)"
case "$ARCH" in
  arm64)
    TRIPLE="aarch64-apple-darwin"
    ;;
  x86_64)
    TRIPLE="x86_64-apple-darwin"
    printf '%s\n' "Note: this Mac is Intel; Bedrock compatibility in runtime-manifest.json requires Apple silicon arm64."
    ;;
  *)
    printf 'Unsupported macOS architecture: %s\n' "$ARCH"
    exit 1
    ;;
esac

export PATH="$HOME/.cargo/bin:/opt/homebrew/bin:/usr/local/bin:$PATH"
for tool in pnpm cargo rustc cmake hdiutil ditto shasum; do
  if ! command -v "$tool" >/dev/null 2>&1; then
    printf 'Required tool is missing: %s\n' "$tool"
    exit 1
  fi
done

bash "$PLATFORM_DIR/scripts/build-core.sh"

(
  cd "$ROOT/shared/ui"
  pnpm install --frozen-lockfile
  pnpm build
)

export APPLE_SIGNING_IDENTITY="${APPLE_SIGNING_IDENTITY:--}"
(
  cd "$ROOT/shared/shell"
  pnpm install --frozen-lockfile
  pnpm tauri build --no-binary-patching --target "$TRIPLE" --bundles app,dmg --config '{"build":{"devUrl":null},"app":{"security":{"devCsp":null}}}'
)

TARGET_DIR="$ROOT/shared/shell/src-tauri/target/$TRIPLE/release"
BUNDLE_DIR="$TARGET_DIR/bundle"
APP="$(find "$BUNDLE_DIR/macos" -maxdepth 1 -type d -name '*.app' 2>/dev/null | head -n 1)"
DMG="$(find "$BUNDLE_DIR/dmg" -maxdepth 1 -type f -name '*.dmg' 2>/dev/null | head -n 1)"
if [ -z "$APP" ] || [ -z "$DMG" ]; then
  printf '%s\n' "Tauri bundle output is incomplete (app or dmg missing)."
  exit 1
fi

RELEASE_DIR="$PLATFORM_DIR/release/macos-$ARCH"
APP_NAME="$(basename "$APP")"
VERSION="$(/usr/libexec/PlistBuddy -c 'Print :CFBundleShortVersionString' "$APP/Contents/Info.plist")"
rm -rf "$RELEASE_DIR"
mkdir -p "$RELEASE_DIR"
ditto "$APP" "$RELEASE_DIR/$APP_NAME"
cp "$DMG" "$RELEASE_DIR/$(basename "$DMG")"
ditto -c -k --keepParent "$APP" "$RELEASE_DIR/all-craft-launcher_${VERSION}_${ARCH}.app.zip"

(
  cd "$RELEASE_DIR"
  shasum -a 256 "$(basename "$DMG")" "all-craft-launcher_${VERSION}_${ARCH}.app.zip" > SHA256SUMS.txt
)
printf 'macOS release files written to %s\n' "$RELEASE_DIR"