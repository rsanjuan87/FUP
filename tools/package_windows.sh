#!/usr/bin/env bash
# Build FUP for Windows x64 and make a portable zip. Run from Git Bash in a Visual Studio
# developer shell (nmake and cl on PATH) with Qt 5.15 (msvc2019_64) first on PATH.
#
# Usage: tools/package_windows.sh [OUT_DIR]      (default: ./dist-windows)
# Env:
#   FUP_APK   companion APK to ship next to FUP.exe (the desktop installs/updates it on phones)
#
# adb and scrcpy are not bundled: FUP downloads them on first run (see docs/tools_release.md).
set -euo pipefail

REPO="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
OUT="${1:-$REPO/dist-windows}"
mkdir -p "$OUT"; OUT="$(cd "$OUT" && pwd)"
WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT

echo "== build"
mkdir -p "$WORK/build"
cd "$WORK/build"
qmake "$(cygpath -m "$REPO/app/FUP.pro")" CONFIG+=release "QMAKE_CXXFLAGS+=/MP" >/dev/null
nmake release
EXE="$(find . -name FUP.exe | head -1)"
[ -n "$EXE" ] || { echo "FUP.exe was not produced" >&2; exit 1; }

echo "== bundle"
PKG="$WORK/FUP"
mkdir -p "$PKG"
cp "$EXE" "$PKG/FUP.exe"
windeployqt --release --no-translations --no-opengl-sw --no-system-d3d-compiler "$PKG/FUP.exe"
if [ -n "${FUP_APK:-}" ] && [ -f "$FUP_APK" ]; then
  cp "$FUP_APK" "$PKG/fup.apk"
  "$REPO/tools/write_apk_metadata.sh" "$FUP_APK" "$PKG/fup.apk.json"
else
  echo "warning: no FUP_APK; FUP will not install the companion app" >&2
fi

echo "== zip"
cd "$WORK"
powershell -NoProfile -Command "Compress-Archive -Path 'FUP' -DestinationPath '$(cygpath -w "$OUT/FUP-windows-x64.zip")' -Force"
echo "== done: $OUT/FUP-windows-x64.zip"
