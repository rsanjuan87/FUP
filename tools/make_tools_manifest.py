#!/usr/bin/env python3
"""Generate tools_manifest.json (schema 1) for the FUP desktop app.

The manifest tells FUP which tools to download on first run:
  - scrcpy client      : built by our fork (rsanjuan87/scrcpy), one archive per platform
  - scrcpy-server      : built by our fork, a single file (version must match the client)
  - adb                : Google platform-tools, pinned versioned URLs and SHA-256

Usage (release):
  tools/make_tools_manifest.py --release fup-tools-5.1.1 --assets-dir DIR --out app/tools_manifest.json

Usage (QA against a local http.server serving DIR):
  tools/make_tools_manifest.py --release fup-tools-qa --local-dir DIR \\
      --base-url http://127.0.0.1:8000 --allow-missing --out DIR/tools_manifest.json

The SHA-256 of the fork assets is always computed from the real files in --assets-dir
(--local-dir is an alias). adb SHA-256 values are pinned below; --fetch-adb downloads the
zips and checks that the pins are still right. A copy of this file lives in the fork as
release/fup_make_tools_manifest.py (used by its workflow): keep both identical.
Only the Python standard library is used.
"""
import argparse
import hashlib
import json
import re
import sys
import urllib.request
from pathlib import Path

SCHEMA = 1
DEFAULT_REPO_URL = "https://github.com/rsanjuan87/scrcpy"

# Pinned Google platform-tools. Values verified by downloading each zip.
ADB_VERSION = "37.0.4"
ADB_BASE = "https://dl.google.com/android/repository"
ADB_PLATFORMS = {
    # one darwin zip serves both architectures
    "macos-arm64": ("platform-tools_r%s-darwin.zip", "afc79bd65189cd57bbd55ee86cecbf5ceac7df986eb44c089fe20b2797112045", "platform-tools/adb"),
    "macos-x64": ("platform-tools_r%s-darwin.zip", "afc79bd65189cd57bbd55ee86cecbf5ceac7df986eb44c089fe20b2797112045", "platform-tools/adb"),
    "linux-x64": ("platform-tools_r%s-linux.zip", "dc3b78d8707b2163a510bc6a4715315e7735df71282d5112544fceeb96ad9ec8", "platform-tools/adb"),
    "windows-x64": ("platform-tools_r%s-win.zip", "03970b47fa3fa4115287c1ed1a47226bbee4d7af467abf42b31ddcdbac02722a", "platform-tools/adb.exe"),
}

# Client assets produced by the fork workflow (release/package_client.sh naming).
# key -> (glob in the assets dir, archive kind, binary name inside the top directory)
CLIENT_PLATFORMS = {
    "macos-arm64": ("scrcpy-macos-aarch64-v*.tar.gz", "tar.gz", "scrcpy"),
    "macos-x64": ("scrcpy-macos-x86_64-v*.tar.gz", "tar.gz", "scrcpy"),
    "linux-x64": ("scrcpy-linux-x86_64-v*.tar.gz", "tar.gz", "scrcpy"),
    "windows-x64": ("scrcpy-win64-v*.zip", "zip", "scrcpy.exe"),
}
SERVER_NAME = "scrcpy-server"


def sha256_file(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def fail(msg):
    print("error: " + msg, file=sys.stderr)
    sys.exit(1)


def find_one(directory, pattern):
    found = sorted(directory.glob(pattern))
    if len(found) > 1:
        fail("more than one file matches %s in %s: %s" % (pattern, directory, [p.name for p in found]))
    return found[0] if found else None


def archive_top_dir(name, kind):
    suffix = "." + kind
    return name[: -len(suffix)]


def build_manifest(args):
    assets = Path(args.assets_dir).resolve()
    if not assets.is_dir():
        fail("assets dir not found: " + str(assets))
    base = (args.base_url or "%s/releases/download/%s" % (DEFAULT_REPO_URL, args.release)).rstrip("/")

    scrcpy_platforms = {}
    versions = set()
    missing = []
    for key, (pattern, kind, binary) in CLIENT_PLATFORMS.items():
        f = find_one(assets, pattern)
        if f is None:
            missing.append(key)
            continue
        m = re.search(r"-v(\d+(?:\.\d+)+)\.(?:tar\.gz|zip)$", f.name)
        if not m:
            fail("cannot read the scrcpy version from " + f.name)
        versions.add(m.group(1))
        scrcpy_platforms[key] = {
            "url": "%s/%s" % (base, f.name),
            "sha256": sha256_file(f),
            "archive": kind,
            "binary": "%s/%s" % (archive_top_dir(f.name, kind), binary),
        }
    if missing and not args.allow_missing:
        fail("missing client archives for %s in %s (use --allow-missing for a partial manifest)" % (missing, assets))
    if not scrcpy_platforms:
        fail("no client archive found in " + str(assets))

    server = assets / SERVER_NAME
    if not server.is_file():
        fail("missing %s in %s" % (SERVER_NAME, assets))

    if args.scrcpy_version:
        versions.add(args.scrcpy_version)
    if len(versions) != 1:
        fail("client archives disagree on the scrcpy version: %s" % sorted(versions))
    scrcpy_version = versions.pop()

    adb_platforms = {}
    for key, (name_tpl, sha, binary) in ADB_PLATFORMS.items():
        name = name_tpl % ADB_VERSION
        local = assets / name
        if args.base_url and local.is_file():
            # QA: a copy of the zip (or a stand-in) is served next to the other assets
            url, digest = "%s/%s" % (base, name), sha256_file(local)
        else:
            url, digest = "%s/%s" % (ADB_BASE, name), sha
        adb_platforms[key] = {"url": url, "sha256": digest, "archive": "zip", "binary": binary}

    return {
        "schema": SCHEMA,
        "release": args.release,
        "tools": {
            "adb": {"version": ADB_VERSION, "platforms": adb_platforms},
            "scrcpy": {"version": scrcpy_version, "platforms": scrcpy_platforms},
            "scrcpy-server": {
                "version": scrcpy_version,
                "url": "%s/%s" % (base, SERVER_NAME),
                "sha256": sha256_file(server),
                "archive": "none",
                "binary": SERVER_NAME,
            },
        },
    }


def check_url(url):
    """HEAD, falling back to a ranged GET (some hosts refuse HEAD)."""
    for method, extra in (("HEAD", {}), ("GET", {"Range": "bytes=0-0"})):
        req = urllib.request.Request(url, method=method, headers=extra)
        try:
            with urllib.request.urlopen(req, timeout=30) as r:
                if r.status in (200, 206):
                    return True
        except Exception:
            continue
    return False


def fetch_and_verify_adb():
    seen = {}
    for key, (name_tpl, sha, _binary) in ADB_PLATFORMS.items():
        url = "%s/%s" % (ADB_BASE, name_tpl % ADB_VERSION)
        if url in seen:
            continue
        h = hashlib.sha256()
        with urllib.request.urlopen(url, timeout=120) as r:
            for chunk in iter(lambda: r.read(1 << 20), b""):
                h.update(chunk)
        seen[url] = h.hexdigest()
        ok = seen[url] == sha
        print("%s %s %s" % ("OK  " if ok else "FAIL", seen[url], url), file=sys.stderr)
        if not ok:
            fail("pinned sha256 for %s is stale (got %s)" % (url, seen[url]))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--release", required=True, help="release tag, e.g. fup-tools-5.1.1")
    ap.add_argument("--assets-dir", "--local-dir", dest="assets_dir", required=True,
                    help="directory with the release assets (archives and scrcpy-server)")
    ap.add_argument("--base-url", help="URL prefix of the assets (default: the GitHub release of the fork)")
    ap.add_argument("--scrcpy-version", help="expected scrcpy version (default: read from the archive names)")
    ap.add_argument("--allow-missing", action="store_true", help="accept a partial set of client platforms")
    ap.add_argument("--check-urls", choices=("none", "adb", "all"), default="none",
                    help="HEAD every adb URL, or every URL, and fail if one does not answer")
    ap.add_argument("--fetch-adb", action="store_true", help="download the pinned adb zips and check their sha256")
    ap.add_argument("--out", help="output file (default: stdout)")
    args = ap.parse_args()

    if args.fetch_adb:
        fetch_and_verify_adb()
    manifest = build_manifest(args)

    if args.check_urls != "none":
        urls = []
        t = manifest["tools"]
        for p in t["adb"]["platforms"].values():
            urls.append(p["url"])
        if args.check_urls == "all":
            urls += [p["url"] for p in t["scrcpy"]["platforms"].values()] + [t["scrcpy-server"]["url"]]
        bad = [u for u in sorted(set(urls)) if not check_url(u)]
        for u in sorted(set(urls)):
            print("%s %s" % ("FAIL" if u in bad else "OK  ", u), file=sys.stderr)
        if bad:
            fail("%d URL(s) did not answer" % len(bad))

    text = json.dumps(manifest, indent=2) + "\n"
    if args.out:
        Path(args.out).write_text(text)
        print("wrote " + args.out, file=sys.stderr)
    else:
        sys.stdout.write(text)


if __name__ == "__main__":
    main()
