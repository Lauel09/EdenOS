#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""C104 parity classifier: compare host and guest probe output per check.

Usage: C104-classify.py HOST.txt GUEST.txt

A check is "C104 <name> <rest>"; continuation lines are appended to the
previous check's rest. Prints MATCH/DIFF per check name and exits 0 only
when every host check matches the guest and both sides reached C104-DONE.
"""
import sys


def parse(path):
    checks = {}
    order = []
    done = None
    begin = False
    last = None
    for line in open(path, encoding="utf-8", errors="replace"):
        line = line.rstrip("\n")
        if line == "C104-BEGIN":
            begin = True
            last = None
            continue
        if line.startswith("C104-DONE"):
            done = line
            last = None
            continue
        if line.startswith("C104 "):
            rest = line[5:]
            name, _, tail = rest.partition(" ")
            checks[name] = tail
            order.append(name)
            last = name
        elif last is not None:
            checks[last] += "\n" + line
    return begin, checks, order, done


def main():
    if len(sys.argv) != 3:
        print("usage: C104-classify.py HOST.txt GUEST.txt", file=sys.stderr)
        return 2
    hb, host, horder, hdone = parse(sys.argv[1])
    gb, guest, gorder, gdone = parse(sys.argv[2])
    diffs = 0
    if not (hb and gb):
        print("DIFF missing C104-BEGIN marker host=%d guest=%d" % (hb, gb))
        diffs += 1
    for name in horder:
        if name not in guest:
            print("DIFF %s missing in guest" % name)
            diffs += 1
            continue
        if host[name] == guest[name]:
            print("MATCH %s" % name)
        else:
            print("DIFF %s host=[%s] guest=[%s]" %
                  (name, host[name], guest[name]))
            diffs += 1
    if hdone is None or gdone is None:
        print("DIFF missing C104-DONE host=%s guest=%s" % (hdone, gdone))
        diffs += 1
    print("C104-CLASSIFY: %s (%d checks, %d diffs)" %
          ("PASS" if diffs == 0 else "FAIL", len(horder), diffs))
    return 0 if diffs == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
