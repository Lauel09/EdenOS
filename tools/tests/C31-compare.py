#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Compare C31 host golden with a raw guest capture, per check id.

Usage: C31-compare.py HOST.txt GUEST.txt
Lines are keyed by their first token after the C31/C31v/C31x prefix. C31
lines must match; C31v lines are recorded variants (printed only when they
differ); C31x lines are tracked expected differences (XFAIL when they still
differ, XPASS when they match again).
Exit 0 when every must-match line is identical and present on both sides.
"""
import sys


def load(path):
    must, var, xfail = {}, {}, {}
    for raw in open(path, "r", errors="replace"):
        line = raw.rstrip("\r\n")
        if line.startswith("C31v "):
            body = line[5:]
            var.setdefault(body.split(" ", 1)[0], []).append(body)
        elif line.startswith("C31x "):
            body = line[5:]
            xfail.setdefault(body.split(" ", 1)[0], []).append(body)
        elif line.startswith("C31 "):
            body = line[4:]
            must.setdefault(body.split(" ", 1)[0], []).append(body)
    return must, var, xfail


def main():
    if len(sys.argv) != 3:
        print(__doc__)
        return 2
    hm, hv, hx = load(sys.argv[1])
    gm, gv, gx = load(sys.argv[2])
    diffs = 0
    matched = 0
    for key in hm:
        h = hm[key]
        g = gm.get(key)
        if g == h:
            matched += len(h)
            continue
        diffs += 1
        print("DIFF %s\n  host=%s\n  guest=%s" %
              (key, h, g if g is not None else "<missing>"))
    for key in gm:
        if key not in hm:
            diffs += 1
            print("DIFF %s guest-only=%s" % (key, gm[key]))
    variants = 0
    for key in hv:
        if gv.get(key) != hv[key]:
            variants += 1
            print("VARIANT %s host=%s guest=%s" % (key, hv[key], gv.get(key)))
    xfails = xpasses = 0
    for key in hx:
        if gx.get(key) == hx[key]:
            xpasses += 1
            print("XPASS %s (promote to must-match)" % key)
        else:
            xfails += 1
            print("XFAIL %s host=%s guest=%s" % (key, hx[key], gx.get(key)))
    print("C31-COMPARE hostlines=%d guestlines=%d matched=%d hard-diffs=%d variant-diffs=%d xfail=%d xpass=%d" %
          (sum(len(v) for v in hm.values()), sum(len(v) for v in gm.values()),
           matched, diffs, variants, xfails, xpasses))
    return 0 if diffs == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
