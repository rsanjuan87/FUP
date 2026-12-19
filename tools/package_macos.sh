#!/usr/bin/env bash
# Build, bundle (macdeployqt), ad-hoc sign and smoke-check FUP.app on macOS.
#
# Usage: tools/package_macos.sh [OUT_DIR] [BUILD_DIR]
#   OUT_DIR    where FUP.app (and FUP.dmg if FUP_MAKE_DMG=1) are written
#              (default: /Users/san/Projects/FUP/dist)
#   BUILD_DIR  shadow build dir (default: OUT_DIR/build)
#
# Env:
#   QT_PREFIX          Qt 5 prefix (default /opt/homebrew/opt/qt@5)
#   FUP_BUNDLE_PREFIX  bundle id prefix passed to qmake (default org.santech)
#   FUP_MAKE_DMG=1     also create FUP.dmg in OUT_DIR
#   FUP_SIGN_IDENTITY  codesign identity (default "-" for ad-hoc signing)
#   FUP_SKIP_TOOLS_CHECK=1    skip the check of app/tools_manifest.json (see below)
#   FUP_TOOLS_CHECK_URLS=1    also HEAD every URL of that manifest (needs network and a
#                             published release; use it right before shipping)
#
# adb and scrcpy are NOT bundled: FUP downloads adb (Google platform-tools), the scrcpy
# client and the scrcpy-server (our fork, rsanjuan87/scrcpy) on first run, using
# app/tools_manifest.json, which is embedded in the binary as a Qt resource. So this
# script needs neither Homebrew's scrcpy nor adb, and it checks that
#   - app/tools_manifest.json is valid and lists every tool for this Mac's architecture
#   - app/imgs.qrc embeds it
#   - the bundle contains no adb, scrcpy or scrcpy-server binary
# See docs/tools_release.md.
#
# Writes only inside OUT_DIR / BUILD_DIR. It registers the final stable bundle
# with LaunchServices and launches only /Users/san/Projects/FUP/dist/FUP.app.
set -euo pipefail

REPO="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
QT_PREFIX="${QT_PREFIX:-/opt/homebrew/opt/qt@5}"
BUNDLE_PREFIX="${FUP_BUNDLE_PREFIX:-org.santech}"
QMAKE="$QT_PREFIX/bin/qmake"
MACDEPLOYQT="$QT_PREFIX/bin/macdeployqt"

[ "$(uname -s)" = Darwin ] || { echo "macOS only" >&2; exit 1; }
for t in "$QMAKE" "$MACDEPLOYQT"; do
  [ -x "$t" ] || { echo "missing tool: $t" >&2; exit 1; }
done

OUT="${1:-/Users/san/Projects/FUP/dist}"
mkdir -p "$OUT"
OUT="$(cd "$OUT" && pwd)"
BUILD="${2:-$(mktemp -d "${TMPDIR:-/tmp}/fup_build.XXXXXX")}"
mkdir -p "$BUILD"
BUILD="$(cd "$BUILD" && pwd)"
case "$BUILD" in "$REPO"/app|"$REPO"/app/*) echo "do not build inside app/" >&2; exit 1;; esac

echo "== tools manifest (app/tools_manifest.json)"
if [ "${FUP_SKIP_TOOLS_CHECK:-0}" = 1 ]; then
  echo "skipped (FUP_SKIP_TOOLS_CHECK=1)"
else
  case "$(uname -m)" in arm64) TOOLS_KEY=macos-arm64;; *) TOOLS_KEY=macos-x64;; esac
  python3 -I - "$REPO/app/tools_manifest.json" "$TOOLS_KEY" "${FUP_TOOLS_CHECK_URLS:-0}" <<'PY' || { echo "tools manifest check failed (FUP_SKIP_TOOLS_CHECK=1 to skip)" >&2; exit 1; }
import json, re, sys, urllib.request
path, key, check_urls = sys.argv[1], sys.argv[2], sys.argv[3] == "1"
try:
    m = json.load(open(path))
except Exception as e:
    sys.exit("cannot read %s: %s" % (path, e))
errs, urls = [], []
if m.get("schema") != 1:
    errs.append("schema must be 1")
if not re.match(r"^fup-tools-\d+(\.\d+)+$", str(m.get("release", ""))):
    errs.append("release must look like fup-tools-X.Y.Z")
t = m.get("tools", {})
def entry(e, what):
    for f in ("url", "sha256", "archive", "binary"):
        if not e.get(f):
            errs.append("%s: missing %s" % (what, f))
    if not re.match(r"^[0-9a-f]{64}$", e.get("sha256", "")):
        errs.append("%s: sha256 is not 64 hex chars" % what)
    if not str(e.get("url", "")).startswith("https://"):
        errs.append("%s: url must be https" % what)
    urls.append(e.get("url"))
for name in ("adb", "scrcpy"):
    plats = t.get(name, {}).get("platforms", {})
    if key not in plats:
        errs.append("%s has no entry for %s" % (name, key))
    else:
        entry(plats[key], "%s/%s" % (name, key))
srv = t.get("scrcpy-server")
if not srv:
    errs.append("scrcpy-server missing")
else:
    entry(srv, "scrcpy-server")
    if srv.get("version") != t.get("scrcpy", {}).get("version"):
        errs.append("scrcpy and scrcpy-server versions differ (the client refuses a different server)")
if errs:
    sys.exit("\n".join(errs))
if check_urls:
    for u in sorted(set(urls)):
        ok = False
        for method, hdr in (("HEAD", {}), ("GET", {"Range": "bytes=0-0"})):
            try:
                with urllib.request.urlopen(urllib.request.Request(u, method=method, headers=hdr), timeout=30) as r:
                    ok = r.status in (200, 206)
            except Exception:
                pass
            if ok:
                break
        print(("OK   " if ok else "FAIL ") + u)
        if not ok:
            sys.exit("URL does not answer: " + u)
print("manifest OK: release %s, scrcpy %s, platform %s" % (m["release"], t["scrcpy"]["version"], key))
PY
  grep -q 'tools_manifest.json' "$REPO/app/imgs.qrc" \
    || echo "warning: app/imgs.qrc does not embed tools_manifest.json (the app would start without a manifest)" >&2
fi

echo "== build ($BUILD)"
( cd "$BUILD"
  "$QMAKE" "$REPO/app/FUP.pro" CONFIG+=release "QMAKE_TARGET_BUNDLE_PREFIX=$BUNDLE_PREFIX"
  make -j"$(sysctl -n hw.ncpu)" )

[ -d "$BUILD/FUP.app" ] || { echo "FUP.app not produced" >&2; exit 1; }
APP="$OUT/FUP.app"
rm -rf "$APP"
cp -R "$BUILD/FUP.app" "$APP"

# The desktop installs the Android companion when a phone does not have it.
APK="${FUP_APK:-$REPO/server/app/build/outputs/apk/debug/app-debug.apk}"
if [ -f "$APK" ]; then
  mkdir -p "$APP/Contents/Resources"
  cp "$APK" "$APP/Contents/Resources/fup.apk"
  # Metadata next to the APK: the desktop validates the sha256 and updates phones whose
  # companion has a lower versionCode (see app/companion_apk.cpp).
  "$REPO/tools/write_apk_metadata.sh" "$APK" "$APP/Contents/Resources/fup.apk.json"
else
  echo "warning: no APK at $APK; build it or set FUP_APK (auto-install will not work)" >&2
fi

# The OTP detection rules ship inside the app; the same file is published with each release so
# installed apps can pick up improvements (see app/otp_rules_updater.cpp).
cp "$REPO/app/otp_rules.json" "$OUT/otp_rules.json"

echo "== macdeployqt"
"$MACDEPLOYQT" "$APP"

# macdeployqt skips iconengines/libqsvgicon (needed for QIcon from .svg) on some
# Homebrew layouts: copy it and point its Qt references at the bundled frameworks.
ICON_PLUGIN="$APP/Contents/PlugIns/iconengines/libqsvgicon.dylib"
if [ ! -f "$ICON_PLUGIN" ]; then
  echo "== adding iconengines/libqsvgicon.dylib (not deployed by macdeployqt)"
  mkdir -p "$APP/Contents/PlugIns/iconengines"
  cp "$QT_PREFIX/plugins/iconengines/libqsvgicon.dylib" "$ICON_PLUGIN"
  chmod u+w "$ICON_PLUGIN"
  while IFS= read -r dep; do
    fw="$(printf '%s' "$dep" | sed -E 's#.*/(Qt[A-Za-z]+)\.framework/.*#\1#')"
    install_name_tool -change "$dep" "@executable_path/../Frameworks/$fw.framework/Versions/5/$fw" "$ICON_PLUGIN"
  done < <(otool -L "$ICON_PLUGIN" | awk 'NR>1{print $1}' | grep -E '/Qt[A-Za-z]+\.framework/')
fi

# Plugins such as imageformats/libqwebp.dylib need Homebrew libwebp, which
# macdeployqt copies, but libwebp's @rpath/libsharpyuv.0.dylib is not always
# deployed: copy it, give it a bundle-relative install name and fix its
# non-system references. Other missing @rpath libraries are caught (and fail
# the build) by the resolution check below.
SHARPYUV="$APP/Contents/Frameworks/libsharpyuv.0.dylib"
if [ -f "$APP/Contents/Frameworks/libwebp.7.dylib" ] && [ ! -f "$SHARPYUV" ]; then
  SRC=""
  if command -v brew >/dev/null 2>&1; then
    WP="$(brew --prefix webp 2>/dev/null || true)"
    [ -n "$WP" ] && [ -f "$WP/lib/libsharpyuv.0.dylib" ] && SRC="$WP/lib/libsharpyuv.0.dylib"
  fi
  if [ -z "$SRC" ]; then
    for c in /opt/homebrew/opt/webp/lib /opt/homebrew/lib /usr/local/opt/webp/lib /usr/local/lib; do
      [ -f "$c/libsharpyuv.0.dylib" ] && { SRC="$c/libsharpyuv.0.dylib"; break; }
    done
  fi
  [ -n "$SRC" ] || { echo "libsharpyuv.0.dylib needed by libwebp but not found (brew install webp)" >&2; exit 1; }
  echo "== adding libsharpyuv.0.dylib from $SRC (not deployed by macdeployqt)"
  cp -L "$SRC" "$SHARPYUV"
  chmod u+w "$SHARPYUV"
  install_name_tool -id "@executable_path/../Frameworks/libsharpyuv.0.dylib" "$SHARPYUV"
  while IFS= read -r dep; do
    base="$(basename "$dep")"
    [ -f "$APP/Contents/Frameworks/$base" ] || { echo "libsharpyuv depends on $dep, not bundled" >&2; exit 1; }
    install_name_tool -change "$dep" "@executable_path/../Frameworks/$base" "$SHARPYUV"
  done < <(otool -L "$SHARPYUV" | tail -n +2 | awk '{print $1}' | grep -Ev '^(/usr/lib/|/System/|@)' | grep -v -x "$SRC" || true)
fi

# macdeployqt also pulls QtQml/QtQuick/QtVirtualKeyboard (and their plugins)
# through libqcocoa's optional virtual-keyboard input context. FUP is a pure
# QtWidgets app (QT += core gui svg network widgets websockets in FUP.pro) and
# never uses QML, Qt Quick, an on-screen keyboard, QtPrintSupport APIs or the
# deprecated Qt 5 bearer management, so these are removed (explicit lists, not
# blind deletion) after macdeployqt and before signing.
#
# Allowed Qt frameworks = FUP.pro modules + transitive closure of the required
# plugins (otool -L): QtDBus and QtPrintSupport are linked by platforms/libqcocoa
# and must stay.
ALLOWED_FRAMEWORKS="QtCore QtDBus QtGui QtNetwork QtPrintSupport QtSvg QtWebSockets QtWidgets"
REMOVE_FRAMEWORKS="QtQml QtQmlModels QtQuick QtVirtualKeyboard"
REMOVE_PLUGIN_DIRS="platforminputcontexts virtualkeyboard bearer"

echo "== pruning unneeded frameworks/plugins"
for fw in $REMOVE_FRAMEWORKS; do
  if [ -d "$APP/Contents/Frameworks/$fw.framework" ]; then
    echo "remove framework $fw"; rm -rf "$APP/Contents/Frameworks/$fw.framework"
  fi
done
for d in $REMOVE_PLUGIN_DIRS; do
  if [ -d "$APP/Contents/PlugIns/$d" ]; then
    echo "remove plugins $d"; rm -rf "$APP/Contents/PlugIns/$d"
  fi
done

# Whatever Qt framework is left must be on the allow list.
for d in "$APP"/Contents/Frameworks/Qt*.framework; do
  n="$(basename "$d" .framework)"
  case " $ALLOWED_FRAMEWORKS " in
    *" $n "*) ;;
    *) echo "UNEXPECTED framework $n in bundle (not in ALLOWED_FRAMEWORKS); review FUP.pro / the allow list" >&2; exit 1;;
  esac
done

# Closure check: no remaining Mach-O may reference a removed framework, and every
# bundled-framework reference must resolve to a file that still exists.
echo "== otool closure check (removed frameworks, @rpath/@executable_path resolution)"
closure_bad=0
check_closure() {
  local f="$1" dep fw tgt rp
  while IFS= read -r dep; do
    for fw in $REMOVE_FRAMEWORKS; do
      case "$dep" in
        */"$fw".framework/*) echo "DANGLING in $f: references removed $fw ($dep)"; closure_bad=1;;
      esac
    done
    case "$dep" in
      @executable_path/*) tgt="$APP/Contents/MacOS/${dep#@executable_path/}";;
      @loader_path/*)     tgt="$(dirname "$f")/${dep#@loader_path/}";;
      @rpath/*)
        # resolve against the image's own LC_RPATH entries
        tgt=""
        while IFS= read -r rp; do
          case "$rp" in
            @executable_path/*) rp="$APP/Contents/MacOS/${rp#@executable_path/}";;
            @loader_path/*)     rp="$(dirname "$f")/${rp#@loader_path/}";;
          esac
          [ -e "$rp/${dep#@rpath/}" ] && { tgt="$rp/${dep#@rpath/}"; break; }
        done < <(otool -l "$f" | awk '/cmd LC_RPATH/{r=1} r&&/path /{print $2; r=0}')
        [ -n "$tgt" ] || { echo "MISSING @rpath in $f: $dep (not found via its LC_RPATH)"; closure_bad=1; continue; };;
      *) continue;;
    esac
    [ -e "$tgt" ] || { echo "MISSING target in $f: $dep"; closure_bad=1; }
  done < <(otool -L "$f" | tail -n +2 | awk '{print $1}')
}
check_closure "$APP/Contents/MacOS/FUP"
while IFS= read -r f; do check_closure "$f"; done < <(find "$APP/Contents/PlugIns" -name '*.dylib')
while IFS= read -r f; do check_closure "$f"; done < <(find "$APP/Contents/Frameworks" -type f -perm -u+x -not -name '*.plist')
[ "$closure_bad" = 0 ] || { echo "otool closure: dangling or unresolved references found" >&2; exit 1; }
echo "otool closure: OK (no reference to: $REMOVE_FRAMEWORKS; all @rpath/@executable_path/@loader_path references resolve inside the bundle)"

echo "== bundled frameworks"
ls "$APP/Contents/Frameworks"
echo "== bundled plugins"
( cd "$APP/Contents/PlugIns" && find . -type f -name '*.dylib' | sort )

for need in QtWebSockets.framework QtCore.framework QtWidgets.framework QtSvg.framework QtNetwork.framework; do
  [ -d "$APP/Contents/Frameworks/$need" ] || { echo "MISSING $need" >&2; exit 1; }
done
for need in platforms/libqcocoa.dylib imageformats/libqsvg.dylib iconengines/libqsvgicon.dylib; do
  [ -f "$APP/Contents/PlugIns/$need" ] || { echo "MISSING plugin $need" >&2; exit 1; }
done

echo "== otool check (non-system, non-bundle references)"
bad=0
check_bin() {
  local f="$1" line own
  own="$(otool -D "$f" | tail -n +2 || true)"   # the file's own install name is not a dependency
  while IFS= read -r line; do
    case "$line" in
      /usr/lib/*|/System/*|@executable_path/*|@loader_path/*|@rpath/*) ;;
      *) [ "$line" = "$own" ] && continue
         echo "UNBUNDLED in $f: $line"; bad=1;;
    esac
  done < <(otool -L "$f" | tail -n +2 | awk '{print $1}')
}
check_bin "$APP/Contents/MacOS/FUP"
while IFS= read -r f; do check_bin "$f"; done < <(find "$APP/Contents/PlugIns" -name '*.dylib')
while IFS= read -r f; do check_bin "$f"; done < <(find "$APP/Contents/Frameworks" -type f -perm -u+x -not -name '*.plist')
[ "$bad" = 0 ] && echo "otool: no /opt/homebrew or other external references" || { echo "otool: external references found" >&2; exit 1; }

echo "== no downloaded tools inside the bundle"
if find "$APP" \( -name adb -o -name scrcpy -o -name scrcpy-server -o -name 'scrcpy-*' -o -name fastboot \) | grep .; then
  echo "adb/scrcpy must be downloaded at first run, not bundled" >&2; exit 1
fi
echo "ok: none"

SIGN_IDENTITY="${FUP_SIGN_IDENTITY:--}"
# Helper copied into one notifier app per phone app (banner icon); built by FUP.pro.
[ -x "$APP/Contents/Resources/fup_notifier" ] \
  || { echo "fup_notifier helper missing from the bundle (see app/mac_notifier/fup_notifier.m)" >&2; exit 1; }

echo "== codesign (${SIGN_IDENTITY})"
codesign --force --deep --sign "$SIGN_IDENTITY" "$APP"
codesign --verify --deep --strict --verbose=2 "$APP"
echo "codesign verify OK"

echo "== Info.plist smoke check"
PL="$APP/Contents/Info.plist"
plutil -lint "$PL"
BID="$(/usr/libexec/PlistBuddy -c 'Print :CFBundleIdentifier' "$PL")"
SCHEME="$(/usr/libexec/PlistBuddy -c 'Print :CFBundleURLTypes:0:CFBundleURLSchemes:0' "$PL")"
echo "CFBundleIdentifier=$BID  URLScheme=$SCHEME"
[ "$SCHEME" = fup ] || { echo "fup URL scheme missing" >&2; exit 1; }
case "$BID" in
  ""|com.yourcompany.*) echo "BAD CFBundleIdentifier: $BID" >&2; exit 1;;
esac

if [ "${FUP_MAKE_DMG:-0}" = 1 ]; then
  echo "== dmg"
  rm -f "$OUT/FUP.dmg"
  hdiutil create -volname FUP -srcfolder "$APP" -ov -format UDZO "$OUT/FUP.dmg"
  ls -lh "$OUT/FUP.dmg"
fi

# The stable path is what macOS Notification Center, LaunchServices and the fup:// handler remember.
# Never open a scratch build directory from the script.
if [ "$OUT" = "/Users/san/Projects/FUP/dist" ] || [ "$OUT" = "/Users/san/Projects/FUP/dist/" ]; then
  LSREG=/System/Library/Frameworks/CoreServices.framework/Frameworks/LaunchServices.framework/Support/lsregister
  # One FUP.app only: every other copy with this bundle id (build folders, old test bundles) is
  # forgotten by LaunchServices, or "Open With", fup:// links and the Quick Action may start the wrong one.
  echo "== single FUP.app (forget every other copy)"
  STABLE="$(cd "$(dirname "$APP")" && pwd)/$(basename "$APP")"
  { mdfind "kMDItemCFBundleIdentifier == '$BID'" 2>/dev/null
    "$LSREG" -dump 2>/dev/null | sed -n 's/^path: *\(.*FUP[A-Za-z0-9 _-]*\.app\) (0x[0-9a-f]*)$/\1/p'
  } | sort -u | while IFS= read -r other; do
    [ -n "$other" ] || continue
    [ "$other" = "$STABLE" ] && continue
    # Only bundles of FUP itself; the per-app launchers FUP writes live under ~/Applications and stay.
    case "$other" in "$HOME"/Applications/*) continue;; esac
    ID="$(/usr/libexec/PlistBuddy -c 'Print :CFBundleIdentifier' "$other/Contents/Info.plist" 2>/dev/null || true)"
    if [ -z "$ID" ] || [ "$ID" = "$BID" ] || [ "$ID" = "com.yourcompany.FUP" ]; then
      "$LSREG" -u "$other" >/dev/null 2>&1 || true
      # The scratch build of this run is deleted; other existing copies are only forgotten.
      [ "$other" = "$BUILD/FUP.app" ] && rm -rf "$other"
    fi
  done
  echo "== register stable bundle"
  "$LSREG" -f "$APP" >/dev/null 2>&1 || true
  if [ "${FUP_LAUNCH:-1}" = 1 ]; then
    echo "== launch stable bundle"
    pkill -f '/FUP.app/Contents/MacOS/FUP' 2>/dev/null || true
    sleep 1
    open "$APP"
  fi
fi

echo "== done: $APP"
