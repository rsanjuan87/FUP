#!/usr/bin/env bash
# Build FUP for Linux (x86_64 or aarch64, whatever this machine is) and pack it as:
#   AppImage   FUP-linux-<arch>.AppImage    Qt and every library bundled
#   deb        fup_<ver>_<amd64|arm64>.deb  depends on the system's Qt packages (listed from the binary)
#   rpm        fup-<ver>-1.<arch>.rpm       same, as RPM requirements
#
# Usage: tools/package_linux.sh [OUT_DIR]      (default: ./dist-linux)
# Env:
#   QMAKE         qmake of Qt 5.15 (default: qmake)
#   FUP_APK       companion APK to ship (the desktop installs/updates it on phones)
#   FUP_FORMATS   formats to make, default "appimage deb rpm"
#
# Needs: Qt 5.15 dev packages (qtbase, svg, websockets, tools), make, a C++17 compiler, ImageMagick
# (the icon is not square), curl; dpkg-dev for deb and rpm for rpm. linuxdeploy and its Qt plugin
# are downloaded. adb and scrcpy are not bundled: FUP downloads them on first run (see
# docs/tools_release.md).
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

FORMATS="${FUP_FORMATS:-appimage deb rpm}"
VERSION="$(sed -n 's/^VERSION *= *\(.*\)/\1/p' "$REPO/app/FUP.pro" | head -1)"

# A tree with the system layout (/usr/bin, /usr/share/...) for the native packages. The desktop finds the APK at
# ../share/fup/fup.apk relative to its binary, which is /usr/share/fup/fup.apk here.
stage_system_tree() {
  local root="$1"
  mkdir -p "$root/usr/bin" "$root/usr/share/fup" "$root/usr/share/applications" \
           "$root/usr/share/icons/hicolor/256x256/apps"
  install -m 0755 "$WORK/build/FUP" "$root/usr/bin/FUP"
  install -m 0644 "$APPDIR/usr/share/applications/fup.desktop" "$root/usr/share/applications/fup.desktop"
  install -m 0644 "$APPDIR/usr/share/icons/hicolor/256x256/apps/fup.png" "$root/usr/share/icons/hicolor/256x256/apps/fup.png"
  if [ -f "$APPDIR/usr/share/fup/fup.apk" ]; then
    install -m 0644 "$APPDIR/usr/share/fup/fup.apk" "$root/usr/share/fup/fup.apk"
    install -m 0644 "$APPDIR/usr/share/fup/fup.apk.json" "$root/usr/share/fup/fup.apk.json"
  fi
}

make_deb() {
  echo "== deb"
  command -v dpkg-deb >/dev/null && command -v dpkg-shlibdeps >/dev/null || { echo "dpkg-dev is needed for the deb" >&2; return 1; }
  local deb_arch root depends
  case "$ARCH" in x86_64) deb_arch=amd64 ;; aarch64) deb_arch=arm64 ;; esac
  root="$WORK/deb/fup_${VERSION}_${deb_arch}"
  stage_system_tree "$root"
  # The dependencies come from what the binary links (Qt, libc, ...), so they follow the distribution's package names.
  mkdir -p "$WORK/shlibs/debian"
  printf 'Source: fup\n\nPackage: fup\nArchitecture: any\n' > "$WORK/shlibs/debian/control"
  depends="$(cd "$WORK/shlibs" && dpkg-shlibdeps -O -e "$root/usr/bin/FUP" 2>/dev/null | sed -n 's/^shlibs:Depends=//p')"
  [ -n "$depends" ] || { echo "no dependencies found for the deb" >&2; return 1; }
  echo "Depends: $depends"
  mkdir -p "$root/DEBIAN"
  cat > "$root/DEBIAN/control" <<CONTROL
Package: fup
Version: $VERSION
Architecture: $deb_arch
Maintainer: rsanjuan87 <rsanjuan87@users.noreply.github.com>
Section: utils
Priority: optional
Depends: $depends
Recommends: qt5-image-formats-plugins, libqt5svg5
Homepage: https://github.com/rsanjuan87/FUP
Description: Phone notifications, calls and apps on your computer
 FUP mirrors an Android phone's notifications (with actions and inline reply),
 shows phone calls and opens phone apps in their own windows using scrcpy.
 adb and scrcpy are downloaded on first run.
CONTROL
  dpkg-deb --root-owner-group --build "$root" "$OUT/fup_${VERSION}_${deb_arch}.deb" >/dev/null
  echo "== done: $OUT/fup_${VERSION}_${deb_arch}.deb"
}

make_rpm() {
  echo "== rpm"
  command -v rpmbuild >/dev/null || { echo "rpm is needed for the rpm" >&2; return 1; }
  local stage="$WORK/rpm_stage" top="$WORK/rpm"
  stage_system_tree "$stage"
  mkdir -p "$top"/{BUILD,RPMS,SPECS,SOURCES}
  # No explicit Requires: rpmbuild lists the shared libraries the binary links (libQt5Core.so.5()(64bit), ...), which any
  # distribution's Qt packages provide under their own names.
  cat > "$top/SPECS/fup.spec" <<SPEC
Name:           fup
Version:        $VERSION
Release:        1
Summary:        Phone notifications, calls and apps on your computer
License:        Proprietary
URL:            https://github.com/rsanjuan87/FUP
AutoReqProv:    yes
%global debug_package %{nil}
%global __os_install_post %{nil}

%description
FUP mirrors an Android phone's notifications (with actions and inline reply), shows phone
calls and opens phone apps in their own windows using scrcpy. adb and scrcpy are downloaded
on first run.

%install
mkdir -p %{buildroot}
cp -a $stage/. %{buildroot}/

%files
/usr/bin/FUP
/usr/share/applications/fup.desktop
/usr/share/icons/hicolor/256x256/apps/fup.png
/usr/share/fup
SPEC
  rpmbuild --define "_topdir $top" --target "$ARCH" -bb "$top/SPECS/fup.spec" >/dev/null
  cp "$top"/RPMS/*/fup-"$VERSION"-1.*.rpm "$OUT/"
  echo "== done: $(ls "$OUT"/fup-"$VERSION"-1.*.rpm)"
  rpm -qp --requires "$OUT"/fup-"$VERSION"-1.*.rpm | grep -iE "qt5|rpmlib|libc" | head -8
}

make_appimage() {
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
}

for format in $FORMATS; do
  case "$format" in
    appimage) make_appimage ;;
    deb) make_deb ;;
    rpm) make_rpm ;;
    *) echo "unknown format: $format" >&2; exit 1 ;;
  esac
done
