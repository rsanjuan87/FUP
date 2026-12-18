#!/usr/bin/env bash
# Runs what tools/package_linux.sh produced, to prove each package starts on a clean system.
#
# Usage: tools/smoke_linux.sh DIR        DIR holds FUP-linux-*.AppImage, fup_*.deb and fup-*.rpm
# Needs (CI): sudo apt, and docker for the rpm (installed in a Fedora container).
#
# "Starts" means: no missing library or Qt plugin messages, the binary stays alive for a few
# seconds under the offscreen platform (no display needed), and the companion APK is where the
# desktop looks for it. adb and scrcpy are downloaded by the app on first run, not checked here.
set -uo pipefail

DIR="$(cd "${1:?usage: smoke_linux.sh DIR}" && pwd)"
FAILED=0
BAD='Could not find the Qt platform plugin|could not load the Qt platform plugin|error while loading shared libraries|cannot open shared object|symbol lookup error|no such file or directory.*\.so'

check_log() {  # name, exit code, log file
  local name="$1" code="$2" log="$3"
  if grep -qiE "$BAD" "$log"; then
    echo "FAIL $name: missing libraries or plugins"; grep -iE "$BAD" "$log" | head -5; FAILED=1
  elif [ "$code" -ne 124 ] && [ "$code" -ne 0 ]; then
    echo "FAIL $name: exited with $code"; tail -5 "$log"; FAILED=1
  else
    echo "ok   $name (exit $code)"
  fi
}

for img in "$DIR"/FUP-linux-*.AppImage; do
  [ -e "$img" ] || continue
  chmod +x "$img"
  APPIMAGE_EXTRACT_AND_RUN=1 QT_QPA_PLATFORM=offscreen timeout 10 "$img" > "$DIR/appimage.log" 2>&1
  check_log "AppImage $(basename "$img")" $? "$DIR/appimage.log"
  # Qt, its plugins and the APK must be inside the image.
  APPIMAGE_EXTRACT_AND_RUN=1 "$img" --appimage-extract >/dev/null 2>&1 || true
  if [ -d squashfs-root ]; then
    for need in usr/bin/FUP usr/share/fup/fup.apk usr/share/fup/fup.apk.json \
                usr/plugins/platforms usr/plugins/imageformats usr/plugins/iconengines; do
      [ -e "squashfs-root/$need" ] || { echo "FAIL AppImage lacks $need"; FAILED=1; }
    done
    ls squashfs-root/usr/lib | grep -qE '^libQt5(Core|Widgets|Svg|WebSockets|Network)\.so' \
      || { echo "FAIL AppImage lacks Qt libraries"; FAILED=1; }
    rm -rf squashfs-root
  fi
done

for deb in "$DIR"/fup_*.deb; do
  [ -e "$deb" ] || continue
  dpkg-deb -I "$deb" | grep -E "Depends|Architecture"
  # apt installs whatever the package depends on: it only starts if that list is enough.
  sudo apt-get install -y -qq "$deb" >/dev/null 2>&1 || { echo "FAIL $deb does not install"; sudo apt-get install -y "$deb" 2>&1 | tail -5; FAILED=1; continue; }
  QT_QPA_PLATFORM=offscreen timeout 10 /usr/bin/FUP > "$DIR/deb.log" 2>&1
  check_log "deb $(basename "$deb")" $? "$DIR/deb.log"
  [ -f /usr/share/fup/fup.apk ] || { echo "FAIL deb lacks /usr/share/fup/fup.apk"; FAILED=1; }
  [ -f /usr/share/applications/fup.desktop ] || { echo "FAIL deb lacks the desktop entry"; FAILED=1; }
  sudo apt-get remove -y -qq fup >/dev/null 2>&1
done

for rpm in "$DIR"/fup-*.rpm; do
  [ -e "$rpm" ] || continue
  if ! command -v docker >/dev/null; then echo "skip rpm: no docker"; continue; fi
  docker run --rm -v "$DIR:/pkg:ro" fedora:latest bash -c '
    dnf install -y -q /pkg/'"$(basename "$rpm")"' >/tmp/dnf.log 2>&1 || { echo "FAIL rpm does not install"; tail -8 /tmp/dnf.log; exit 99; }
    QT_QPA_PLATFORM=offscreen timeout 10 /usr/bin/FUP > /tmp/run.log 2>&1; code=$?
    test -f /usr/share/fup/fup.apk || { echo "FAIL rpm lacks /usr/share/fup/fup.apk"; exit 98; }
    cat /tmp/run.log; exit $code' > "$DIR/rpm.log" 2>&1
  code=$?
  if [ "$code" -eq 99 ] || [ "$code" -eq 98 ]; then cat "$DIR/rpm.log"; FAILED=1
  else check_log "rpm $(basename "$rpm") on Fedora" "$code" "$DIR/rpm.log"; fi
done

exit $FAILED
