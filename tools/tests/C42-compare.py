#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""C42 probe output comparison: host golden vs guest serial log.

Extracts the first C42-BEGIN..C42-END block from the guest serial log and
multiset-compares it with the host golden.  Every difference is listed;
nothing is ignored silently.
"""
import sys


def lines_of(path):
    with open(path, encoding="utf-8", errors="replace") as f:
        return [l.rstrip("\r\n") for l in f]


def extract_guest(log):
    out = []
    inside = False
    for line in lines_of(log):
        if "C42-BEGIN" in line:
            if inside:
                break
            inside = True
            out.append("C42-BEGIN")
            continue
        if not inside:
            continue
        if "C42-END" in line:
            out.append("C42-END")
            break
        out.append(line)
    return out


def main():
    if len(sys.argv) < 2:
        print("usage: C42-compare.py <guest-serial-log> [golden]")
        return 2
    golden_path = sys.argv[2] if len(sys.argv) > 2 else \
        "tools/tests/C42-probe.host.txt"
    golden = lines_of(golden_path)
    guest = extract_guest(sys.argv[1])
    if not guest:
        print("C42-COMPARE FAIL no C42-BEGIN block in guest log")
        return 1
    remaining = list(guest)
    diffs = 0
    matched = 0
    for g in golden:
        if g in remaining:
            remaining.remove(g)
            matched += 1
        else:
            print("C42-DIFF missing=%s" % g)
            diffs += 1
    for g in remaining:
        print("C42-DIFF extra=%s" % g)
        diffs += 1
    if diffs:
        print("C42-COMPARE FAIL n=%d matched=%d diffs=%d" %
              (len(golden), matched, diffs))
        return 1
    print("C42-COMPARE PASS n=%d matched=%d" % (len(golden), matched))
    return 0


if __name__ == "__main__":
    sys.exit(main())
