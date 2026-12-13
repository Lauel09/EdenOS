#!/usr/bin/env python3
import os
import re
import subprocess
import sys
import yaml
def load_tbd(path):
    lines = open(path).readlines()
    lines[0] = "---\n"
    return yaml.safe_load("".join(lines))
def arm64_symbols(doc):
    syms = set()
    for entry in doc.get("exports", []) or []:
        targets = entry.get("targets") or []
        if "arm64-macos" not in targets:
            continue
        for field in ("symbols", "weak-symbols", "thread-local-symbols"):
            for s in entry.get(field, []) or []:
                if s.startswith("$ld$"):
                    continue
                syms.add(s)
    return syms
def dylib_exports(path):
    out = subprocess.run(["nm", "-gU", path], capture_output=True, text=True)
    syms = set()
    for line in out.stdout.splitlines():
        parts = line.split()
        if len(parts) == 3:
            syms.add(parts[2])
        elif len(parts) == 2:
            syms.add(parts[1])
    return syms
def main():
    here = os.path.dirname(os.path.abspath(__file__))
    repo = os.path.dirname(os.path.dirname(here))
    sdk = subprocess.run(["xcrun", "--show-sdk-path"], capture_output=True, text=True).stdout.strip()
    sysroot = sys.argv[1] if len(sys.argv) > 1 else os.path.join(repo, "..", "build", "sysroot-arm64")
    out_path = sys.argv[2] if len(sys.argv) > 2 else os.path.join(repo, "out", "C15", "audit.txt")
    lines = ["# C15 libc++/libc++abi export audit", "# sdk: %s" % sdk, "# sysroot: %s" % sysroot]
    total_missing = 0
    for name, guest_rel in (("libc++.1", "usr/lib/libc++.1.dylib"), ("libc++abi", "usr/lib/libc++abi.dylib")):
        doc = load_tbd(os.path.join(sdk, "usr", "lib", name + ".tbd"))
        want = arm64_symbols(doc)
        guest = os.path.join(sysroot, guest_rel)
        have = dylib_exports(guest)
        dep = subprocess.run(["otool", "-D", guest], capture_output=True, text=True).stdout.strip().splitlines()
        install = dep[-1] if dep else "?"
        loaded = subprocess.run(["otool", "-L", guest], capture_output=True, text=True).stdout.strip().splitlines()
        lines.append("%s: install=%s tbd_current=%s tbd_symbols=%d exported=%d missing=%d" % (name, install, doc.get("current-version"), len(want), len(want & have), len(want - have)))
        lines.append("  otool-L: %s" % " | ".join(x.strip() for x in loaded[1:]))
        for s in sorted(want - have):
            lines.append("  MISSING %s" % s)
        lines.append("  extra=%d" % len(have - want))
        for s in sorted(have - want):
            lines.append("  EXTRA %s" % s)
        total_missing += len(want - have)
        if install != doc.get("install-name"):
            lines.append("  INSTALL-MISMATCH tbd=%s" % doc.get("install-name"))
            total_missing += 1
    lines.append("# summary missing=%d" % total_missing)
    os.makedirs(os.path.dirname(out_path), exist_ok=True)
    open(out_path, "w").write("\n".join(lines) + "\n")
    print("wrote %s missing_total=%d" % (out_path, total_missing))
    return 0
if __name__ == "__main__":
    sys.exit(main())
