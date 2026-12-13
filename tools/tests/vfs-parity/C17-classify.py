#!/usr/bin/env python3
import re
import sys

VARIANT_KEYS = {
    "fstype",
    "proc_pidpath-pid1",
    "proc_pidpath-ppid",
}

KNOWN = {}

def load(path):
    out = {}
    order = []
    for line in open(path):
        line = line.rstrip("\n").rstrip("\r")
        parts = line.split(" ", 2)
        if len(parts) >= 2 and parts[0] == "C17V":
            out[parts[1]] = line
            order.append(parts[1])
        elif line in ("C17V-BEGIN", "C17V-END"):
            out[line] = line
            order.append(line)
    return out, order

def main():
    if len(sys.argv) != 3:
        print("usage: C17-classify.py HOST-HFS.txt GUEST.txt")
        return 2
    host, order = load(sys.argv[1])
    guest, _ = load(sys.argv[2])
    ok = True
    for key in order:
        want = host[key]
        got = guest.get(key)
        if got is None:
            print(f"DIFF {key}: missing guest line, host: {want}")
            ok = False
        elif got == want:
            print(f"MATCH {key}")
        elif key in VARIANT_KEYS:
            print(f"VARIANT {key}: host={want!r} guest={got!r}")
        elif key in KNOWN and re.match(KNOWN[key], got):
            print(f"KNOWN {key}: host={want!r} guest={got!r}")
        else:
            print(f"DIFF {key}: host={want!r} guest={got!r}")
            ok = False
    for key in guest:
        if key not in host:
            print(f"DIFF {key}: extra guest line: {guest[key]!r}")
            ok = False
    print("C17-CLASSIFY: PASS" if ok else "C17-CLASSIFY: FAIL")
    return 0 if ok else 1

if __name__ == "__main__":
    sys.exit(main())
