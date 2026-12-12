#!/usr/bin/env python3
"""Audit libdyld exports: guest sysroot dylib vs the host SDK .tbd (and the
live host shared cache for information). Writes out/C7/libdyld-exports-missing.txt."""
import os
import re
import subprocess
import sys

REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
SDK = subprocess.check_output(["xcrun", "--show-sdk-path"], text=True).strip()
TBD = os.path.join(SDK, "usr/lib/system/libdyld.tbd")
GUEST = os.path.join(REPO, "../build/sysroot-arm64/usr/lib/system/libdyld.dylib")
HOST_PATH = "/usr/lib/system/libdyld.dylib"
OUT = os.path.join(REPO, "out/C7/libdyld-exports-missing.txt")


def tbd_symbols(path):
    text = open(path).read()
    syms = set()
    for m in re.finditer(r"\bsymbols:\s*\[(.*?)\]", text, re.S):
        for tok in m.group(1).split(","):
            tok = tok.strip()
            if tok.startswith("_"):
                syms.add(tok)
    return syms


def nm_exports(path):
    out = subprocess.run(["dyld_info", "-exports", path], capture_output=True, text=True)
    if out.returncode != 0:
        raise SystemExit("dyld_info failed on %s: %s" % (path, out.stderr))
    syms = set()
    for line in out.stdout.splitlines():
        m = re.match(r"\s+0x[0-9A-Fa-f]+\s+(\S+)$", line)
        if m and m.group(1).startswith("_"):
            syms.add(m.group(1))
    return syms


def host_exports(path):
    out = subprocess.run(["dyld_info", "-exports", path], capture_output=True, text=True)
    syms = set()
    for line in out.stdout.splitlines():
        m = re.match(r"\s+0x[0-9A-Fa-f]+\s+(\S+)$", line)
        if m and m.group(1).startswith("_"):
            syms.add(m.group(1))
    return syms


def main():
    sdk = tbd_symbols(TBD)
    guest = nm_exports(GUEST)
    host = host_exports(HOST_PATH)
    missing = sorted(sdk - guest)
    extra = sorted(guest - sdk)
    host_only = sorted(host - sdk)
    sdk_only = sorted(sdk - host)
    lines = []
    lines.append("libdyld export audit")
    lines.append("tbd:   %s" % TBD)
    lines.append("guest: %s" % GUEST)
    lines.append("host:  %s (live shared cache, arm64e)" % HOST_PATH)
    lines.append("counts: tbd=%d guest=%d host=%d" % (len(sdk), len(guest), len(host)))
    lines.append("")
    lines.append("== missing in guest (in SDK tbd, not exported by guest libdyld): %d ==" % len(missing))
    lines.extend(missing)
    lines.append("")
    lines.append("== extra in guest (not in SDK tbd): %d ==" % len(extra))
    lines.extend(extra)
    lines.append("")
    lines.append("== host shared cache exports not in SDK tbd (%d) ==" % len(host_only))
    lines.extend(host_only)
    lines.append("")
    lines.append("== SDK tbd symbols not exported by host shared cache (%d) ==" % len(sdk_only))
    lines.extend(sdk_only)
    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    open(OUT, "w").write("\n".join(lines) + "\n")
    print("wrote %s: missing=%d extra=%d host_only=%d sdk_only=%d"
          % (OUT, len(missing), len(extra), len(host_only), len(sdk_only)))


if __name__ == "__main__":
    main()
