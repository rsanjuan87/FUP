#!/usr/bin/env bash
# Writes the metadata file the desktop validates next to the companion APK it ships
# (see app/companion_apk.cpp): package, versionCode, versionName, minSdk and sha256.
# Usage: tools/write_apk_metadata.sh APK OUT_JSON
set -euo pipefail
APK="$1"
OUT="$2"
REPO="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
GRADLE="$REPO/server/app/build.gradle.kts"
value() { sed -n "s/^[[:space:]]*$1 = \"\{0,1\}\([^\"]*\)\"\{0,1\}[[:space:]]*\$/\1/p" "$GRADLE" | head -1; }
if command -v shasum >/dev/null 2>&1; then sum=$(shasum -a 256 "$APK" | cut -d' ' -f1); else sum=$(sha256sum "$APK" | cut -d' ' -f1); fi
printf '{"package":"org.santech.fup","versionCode":%s,"versionName":"%s","minSdk":%s,"sha256":"%s"}\n' \
  "$(value versionCode)" "$(value versionName)" "$(value minSdk)" "$sum" > "$OUT"
