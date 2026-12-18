#!/usr/bin/env bash
# Build FUP and pack it as an AppImage (x86_64 or aarch64, whatever this machine is).
#
# Usage: tools/package_linux.sh [OUT_DIR]      (default: ./dist-linux)
# Env:
#   QMAKE     qmake of Qt 5.15 (default: qmake)
#   FUP_APK   companion APK to ship inside the image (the desktop installs/updates it on phones)
#
# Needs: Qt 5.15 dev packages (qtbase, svg, websockets), make, a C++17 compiler, ImageMagick (the
# icon is not square) and curl. linuxdeploy and its Qt plugin are downloaded. adb and scrcpy are not
# bundled: FUP downloads them on first run (see docs/tools_release.md).
# Writes only inside OUT_DIR and a temporary build dir.
set -euo pipefail

REPO="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
QMAKE="${QMAKE:-qmake}"
OUT="${1:-$REPO/dist-linux}"
mkdir -p "$OUT"; OUT="$(cd "$OUT" && pwd)"
ARCH="$(uname -m)"
case "$ARCH" in x86_64|aarch64) ;; *) echo "unsupported architecture: $ARCH" >&2; exit 1 ;; esac
WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT

echo "== build ($ARCH)"
mkdir -p "$WORK/build"
( cd "$WORK/build" && "$QMAKE" "$REPO/app/FUP.pro" CONFIG+=release >/dev/null && make -j"$(nproc)" )
[ -x "$WORK/build/FUP" ] || { echo "FUP was not produced" >&2; exit 1; }

echo "== AppDir"
APPDIR="$WORK/AppDir"
mkdir -p "$APPDIR/usr/bin" "$APPDIR/usr/share/fup" "$APPDIR/usr/share/applications" \
         "$APPDIR/usr/share/icons/hicolor/256x256/apps"
cp "$WORK/build/FUP" "$APPDIR/usr/bin/FUP"
cat > "$APPDIR/usr/share/applications/fup.desktop" <<'DESKTOP'
[Desktop Entry]
Type=Application
Name=FUP
Comment=Phone notifications, calls and apps on your computer
Exec=FUP
Icon=fup
Categories=Utility;Network;
Terminal=false
StartupWMClass=FUP
DESKTOP
convert "$REPO/imgs/icon.png" -resize 256x256 -background none -gravity center -extent 256x256 \
        "$APPDIR/usr/share/icons/hicolor/256x256/apps/fup.png"

# The desktop looks for the APK at ../share/fup/fup.apk relative to its binary (app/companion_apk.cpp).
if [ -n "${FUP_APK:-}" ] && [ -f "$FUP_APK" ]; then
  cp "$FUP_APK" "$APPDIR/usr/share/fup/fup.apk"
  "$REPO/tools/write_apk_metadata.sh" "$FUP_APK" "$APPDIR/usr/share/fup/fup.apk.json"
else
  echo "warning: no FUP_APK; the AppImage will not install the companion app" >&2
fi

echo "== AppImage"
cd "$WORK"
base=https://github.com/linuxdeploy
curl -fsSL -o linuxdeploy "$base/linuxdeploy/releases/download/continuous/linuxdeploy-$ARCH.AppImage"
curl -fsSL -o linuxdeploy-plugin-qt "$base/linuxdeploy-plugin-qt/releases/download/continuous/linuxdeploy-plugin-qt-$ARCH.AppImage"
chmod +x linuxdeploy linuxdeploy-plugin-qt
export PATH="$WORK:$PATH"
export QMAKE
export APPIMAGE_EXTRACT_AND_RUN=1        # no FUSE needed (CI containers)
export LINUXDEPLOY_OUTPUT_VERSION="$(sed -n 's/^VERSION *= *\(.*\)/\1/p' "$REPO/app/FUP.pro" | head -1)"
export EXTRA_QT_PLUGINS="svg;iconengines"
./linuxdeploy --appdir "$APPDIR" --plugin qt --output appimage

img="$(ls "$WORK"/FUP*.AppImage | head -1)"
cp "$img" "$OUT/FUP-linux-$ARCH.AppImage"
echo "== done: $OUT/FUP-linux-$ARCH.AppImage"
