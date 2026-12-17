#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# Per-case differential: PASS/DIFF/MISSING plus the first differing line.
import re
import sys


CONSOLE_NOISE = re.compile(
    r"^(\[kernel\]|CODE SIGNING:|Failed to send exception|Segmentation fault|Bus error|Illegal instruction)")


def normalize(lines):
    out = []
    for line in lines:
        line = re.sub(r"\b\d+ (Killed|Done)\b", r"PID \1", line)
        if CONSOLE_NOISE.match(line):
            continue
        out.append(line)
    return out


def parse(path):
    cases = {}
    order = []
    name = None
    body = []
    for line in open(path, errors="replace"):
        line = line.rstrip("\n")
        m = re.match(r"^CASE-BEGIN (\S+)$", line)
        if m:
            name = m.group(1)
            body = []
            continue
        m = re.match(r"^CASE-END (\S+) rc=(\d+)$", line)
        if m and name == m.group(1):
            cases[name] = normalize(body + [line])
            order.append(name)
            name = None
            continue
        if name is not None:
            body.append(line)
    return cases, order


def main():
    if len(sys.argv) != 3:
        print("usage: compare.py host.txt guest.txt", file=sys.stderr)
        return 2
    host, order = parse(sys.argv[1])
    guest, _ = parse(sys.argv[2])
    passed = diffs = missing = 0
    names = order + [n for n in guest if n not in host]
    for name in names:
        h = host.get(name)
        g = guest.get(name)
        if h is None or g is None:
            print("MISSING %s (%s)" % (name, "host" if h is None else "guest"))
            missing += 1
            continue
        if h == g:
            print("PASS %s" % name)
            passed += 1
            continue
        diffs += 1
        print("DIFF %s" % name)
        for i in range(max(len(h), len(g))):
            hl = h[i] if i < len(h) else "<missing>"
            gl = g[i] if i < len(g) else "<missing>"
            if hl != gl:
                print("  host : %s" % hl)
                print("  guest: %s" % gl)
                break
    print("SUMMARY pass=%d diff=%d missing=%d total=%d" % (passed, diffs, missing, len(names)))
    return 0 if diffs == 0 and missing == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
