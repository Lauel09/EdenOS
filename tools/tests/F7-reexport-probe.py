#!/usr/bin/env python3
import argparse
import os
import re
import struct
import subprocess
import sys

REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
TARGETS = [
    ("Foundation", "Foundation.framework/Versions/C/Foundation"),
    ("CoreFoundation", "CoreFoundation.framework/Versions/A/CoreFoundation"),
]
LC_LOAD_DYLIB = 0xC
LC_ID_DYLIB = 0xD
LC_REEXPORT_DYLIB = 0x8000001F


def macho_dylibs(path):
    with open(path, "rb") as f:
        data = f.read()
    magic = struct.unpack_from("<I", data, 0)[0]
    if magic != 0xFEEDFACF:
        raise SystemExit("%s: not a thin 64-bit little-endian Mach-O" % path)
    ncmds = struct.unpack_from("<I", data, 16)[0]
    off = 32
    ident, loads, reexports = None, [], []
    for _ in range(ncmds):
        cmd, cmdsize = struct.unpack_from("<II", data, off)
        if cmd in (LC_LOAD_DYLIB, LC_ID_DYLIB, LC_REEXPORT_DYLIB):
            str_off = struct.unpack_from("<I", data, off + 8)[0]
            name = data[off + str_off:off + cmdsize].split(b"\0", 1)[0].decode()
            if cmd == LC_ID_DYLIB:
                ident = name
            elif cmd == LC_REEXPORT_DYLIB:
                reexports.append(name)
            else:
                loads.append(name)
        off += cmdsize
    return ident, loads, reexports


def tbd_reexports(path):
    text = open(path).read()
    m = re.search(r"^reexported-libraries:\s*$", text, re.M)
    if not m:
        return []
    rest = text[m.end():]
    end = re.search(r"^\S", rest, re.M)
    section = rest[:end.start()] if end else rest
    return re.findall(r"'([^']+)'", section)


def tbd_install_name(path):
    m = re.search(r"^install-name:\s*'([^']+)'", open(path).read(), re.M)
    return m.group(1) if m else None


def tbd_path(sdk, name):
    base = os.path.join(sdk, "System/Library/Frameworks", name + ".framework")
    for cand in (os.path.join(base, name + ".tbd"),
                 os.path.join(base, "Versions/A", name + ".tbd"),
                 os.path.join(base, "Versions/C", name + ".tbd")):
        if os.path.exists(cand):
            return cand
    raise SystemExit("host tbd not found for %s under %s" % (name, base))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--sysroot", default=os.path.join(REPO, "..", "build", "sysroot-arm64"))
    ap.add_argument("--sdk", default=None)
    args = ap.parse_args()
    sdk = args.sdk or subprocess.check_output(
        ["xcrun", "--sdk", "macosx", "--show-sdk-path"], text=True).strip()
    ok = True
    for name, rel in TARGETS:
        ours = os.path.join(args.sysroot, "System/Library/Frameworks", rel)
        tbd = tbd_path(sdk, name)
        host_rx = sorted(set(tbd_reexports(tbd)))
        ident, loads, ours_rx = macho_dylibs(ours)
        ours_rx = sorted(set(ours_rx))
        host_ident = tbd_install_name(tbd)
        print("%s: reexports host=%d ours=%d %s" % (
            name, len(host_rx), len(ours_rx),
            "PASS" if host_rx == ours_rx else "FAIL"))
        if host_rx != ours_rx:
            ok = False
            for r in host_rx:
                if r not in ours_rx:
                    print("  missing reexport: %s" % r)
            for r in ours_rx:
                if r not in host_rx:
                    print("  extra reexport: %s" % r)
        print("%s: install-name %s" % (
            name, "PASS" if ident == host_ident else "FAIL host=%s ours=%s" % (host_ident, ident)))
        if ident != host_ident:
            ok = False
    print("RESULT %s" % ("PASS" if ok else "FAIL"))
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
