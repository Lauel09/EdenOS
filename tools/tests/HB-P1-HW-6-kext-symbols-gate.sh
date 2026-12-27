#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
set -eu

SCRIPT_DIR="$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)"
ROOT="$(CDPATH= cd -- "$SCRIPT_DIR/../.." && pwd)"
EXT="${1:-$ROOT/../build/sysroot-amd64/System/Library/Extensions}"
SYS="${2:-$ROOT/out/amd64-sdk/System/Library/Extensions/System.kext}"

PY3=
for p in python3 /usr/bin/python3; do
    if "$p" -I -c 'import plistlib' 2>/dev/null; then
        PY3=$p
        break
    fi
done
[ -n "$PY3" ] || { echo "GATE FAIL: no python3 with plistlib" >&2; exit 2; }

exec "$PY3" -I - "$EXT" "$SYS" <<'PY'
import os, plistlib, subprocess, sys

ext, system = sys.argv[1:]
if not os.path.isdir(ext) or not os.path.isdir(system):
    sys.exit("GATE FAIL: missing %s or %s" % (ext, system))

def nm(flags, path):
    out = subprocess.run(["nm"] + flags + [path], capture_output=True, text=True).stdout
    return {l.split()[0] for l in out.splitlines() if l.strip()}

bundles = {}
for top in (system, ext):
    for base, _, files in os.walk(top):
        if "Info.plist" not in files:
            continue
        with open(os.path.join(base, "Info.plist"), "rb") as f:
            info = plistlib.load(f)
        ident, exe = info.get("CFBundleIdentifier"), info.get("CFBundleExecutable")
        if not ident:
            continue
        paths = [os.path.join(base, d, exe) for d in ("", "MacOS")] if exe else []
        binary = next((p for p in paths if os.path.isfile(p)), None)
        if ident in bundles and bundles[ident][0]:
            continue
        bundles[ident] = (binary, info.get("OSBundleLibraries", {}), top == ext)

exports = {}
def exported(ident):
    if ident not in exports:
        binary = bundles.get(ident, (None,))[0]
        exports[ident] = nm(["-gj"], binary) if binary else set()
    return exports[ident]

bad = checked = 0
for ident, (binary, libs, ours) in sorted(bundles.items()):
    if not ours or not binary:
        continue
    checked += 1
    have = set().union(*(exported(l) for l in libs)) if libs else set()
    for sym in sorted(nm(["-uj"], binary) - have):
        bad += 1
        print("CHECK FAIL: %s needs %s, which none of its libraries exports" % (ident, sym))
if not checked:
    sys.exit("GATE FAIL: no kexts in " + ext)
print("GATE %s: %d kexts checked, %d unresolved" % ("FAIL" if bad else "PASS", checked, bad))
sys.exit(1 if bad else 0)
PY
