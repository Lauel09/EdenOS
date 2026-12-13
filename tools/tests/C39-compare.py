#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Compare the C39 host golden with a guest capture, per check id.

Usage: C39-compare.py HOST.txt GUEST.txt

Lines are keyed by their first token after the C39/C39x prefix. C39 lines
must match exactly; C39x lines are tracked expected differences (XFAIL while
they differ, XPASS when they start matching). Non-C39 lines are ignored.
Exit 0 when every must-match line is identical and present on both sides.
"""
import sys


def load(path):
    must, xfail = {}, {}
    for raw in open(path, "r", errors="replace"):
        line = raw.rstrip("\r\n")
        if line.startswith("C39x "):
            body = line[5:]
            xfail.setdefault(body.split(" ", 1)[0], []).append(body)
        elif line.startswith("C39 "):
            body = line[4:]
            must.setdefault(body.split(" ", 1)[0], []).append(body)
    return must, xfail


def main():
    if len(sys.argv) != 3:
        print(__doc__)
        return 2
    hm, hx = load(sys.argv[1])
    gm, gx = load(sys.argv[2])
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
    xfails = xpasses = 0
    for key in hx:
        if gx.get(key) == hx[key]:
            xpasses += 1
            print("XPASS %s (promote to must-match)" % key)
        else:
            xfails += 1
            print("XFAIL %s host=%s guest=%s" % (key, hx[key], gx.get(key)))
    print("C39-COMPARE host=%d guest=%d matched=%d hard-diffs=%d xfail=%d xpass=%d" %
          (sum(len(v) for v in hm.values()), sum(len(v) for v in gm.values()),
           matched, diffs, xfails, xpasses))
    return 0 if diffs == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
