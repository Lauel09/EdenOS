#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""C35 probe output comparison: host golden vs guest serial log.

The guest root filesystem is HFS, so clonefile success lines follow
Apple's HFS behavior (ENOTSUP) instead of the APFS golden.  Every
difference must be listed; nothing is ignored silently.
"""
import re
import sys

APFS = "out/C35/host/run5.txt"
HFS = "out/C35/host/hfs.txt"
HFS_VARIANT = re.compile(r"^clone\.")


def lines_of(path):
    with open(path, encoding="utf-8", errors="replace") as f:
        return [l.rstrip("\r\n") for l in f]


def extract_guest(log):
    out = []
    inside = False
    for line in lines_of(log):
        if "C35-BEGIN" in line:
            inside = True
        if inside:
            idx = line.find("C35-")
            out.append(line if idx < 0 else line[idx:])
        if "C35-END" in line:
            break
    return out


def main():
    if len(sys.argv) < 2:
        print("usage: C35-compare.py <guest-serial-log>")
        return 2
    golden = lines_of(APFS)
    hfs = lines_of(HFS)
    guest = extract_guest(sys.argv[1])
    hfs_by_name = {l.split(":")[0]: l for l in hfs}
    hard = []
    variants = []
    gl = list(guest)
    for g in golden:
        name = g.split(":")[0]
        if g in gl:
            gl.remove(g)
            continue
        if HFS_VARIANT.match(name):
            h = hfs_by_name.get(name)
            matches = [x for x in gl if (h is not None and x == h) or
                       x.startswith(name + ".")]
            if matches and h is not None:
                for m in matches:
                    gl.remove(m)
                    variants.append((m, "HFS clonefile (Apple ENOTSUP)"))
                continue
            if h is None and g not in hfs:
                variants.append((g, "HFS clonefile: line absent (Apple ENOTSUP)"))
                continue
        hard.append(g)
    for g in gl:
        hard.append("guest-only: " + g)
    print(f"C35-COMPARE hard-diffs={len(hard)} variants={len(variants)} "
          f"hostlines={len(golden)} guestlines={len(guest)}")
    for v, why in variants:
        print(f"VARIANT {v}  [{why}]")
    for h in hard:
        print(f"DIFF {h}")
    return 0 if not hard else 1


if __name__ == "__main__":
    sys.exit(main())
