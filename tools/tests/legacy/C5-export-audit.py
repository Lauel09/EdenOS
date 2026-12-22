#!/usr/bin/env python3
"""C5 export audit: libsystem_* exports in the host SDK .tbd files vs a sysroot.

Usage: C5-export-audit.py [SDK_PATH] [SYSROOT]
Prints per-library symbol gaps to stdout; exit 0 always (audit output only).
"""
import os
import subprocess
import sys

import yaml


def load_tbd(path):
    with open(path) as f:
        lines = f.readlines()
    if lines and lines[0].startswith("---"):
        lines[0] = "---\n"
    return yaml.safe_load("".join(lines))


def arm64_symbols(doc):
    syms = set()
    for entry in doc.get("exports", []) or []:
        targets = entry.get("targets") or []
        if targets and not any("arm64" in t for t in targets):
            continue
        for field in ("symbols", "weak-symbols", "thread-local-symbols"):
            for s in entry.get(field, []) or []:
                if s.startswith("$ld$"):
                    continue
                syms.add(s)
    return syms


def dylib_exports(path):
    out = subprocess.run(["nm", "-gU", path], capture_output=True, text=True)
    if out.returncode != 0:
        return None
    syms = set()
    for line in out.stdout.splitlines():
        parts = line.split()
        if len(parts) == 3:
            syms.add(parts[2])
        elif len(parts) == 2:
            syms.add(parts[1])
    return syms


def main():
    sdk = sys.argv[1] if len(sys.argv) > 1 else subprocess.run(
        ["xcrun", "--show-sdk-path"], capture_output=True, text=True).stdout.strip()
    sysroot = sys.argv[2] if len(sys.argv) > 2 else os.path.join(
        os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))),
        "..", "build", "sysroot-arm64")
    tbd_dir = os.path.join(sdk, "usr", "lib", "system")
    lib_dir = os.path.join(sysroot, "usr", "lib", "system")
    total_missing = 0
    total_missing_libs = 0
    libs = 0
    print("# C5 export audit")
    print("# sdk: %s" % sdk)
    print("# sysroot: %s" % sysroot)
    for name in sorted(os.listdir(tbd_dir)):
        if not name.startswith("libsystem_") or not name.endswith(".tbd"):
            continue
        libs += 1
        doc = load_tbd(os.path.join(tbd_dir, name))
        want = arm64_symbols(doc)
        dylib = name[:-4] + ".dylib"
        path = os.path.join(lib_dir, dylib)
        if not os.path.exists(path):
            total_missing_libs += 1
            print("%s: MISSING-LIBRARY tbd_symbols=%d" % (dylib, len(want)))
            continue
        have = dylib_exports(path)
        if have is None:
            total_missing_libs += 1
            print("%s: NM-FAILED tbd_symbols=%d" % (dylib, len(want)))
            continue
        missing = sorted(want - have)
        total_missing += len(missing)
        print("%s: tbd_symbols=%d exported=%d missing=%d" % (
            dylib, len(want), len(want & have), len(missing)))
        for s in missing:
            print("  MISSING %s" % s)
    print("# summary: libraries=%d missing_libraries=%d missing_symbols=%d" % (
        libs, total_missing_libs, total_missing))
    return 0


if __name__ == "__main__":
    sys.exit(main())
