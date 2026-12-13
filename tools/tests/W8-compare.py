#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
import re, sys
KNOWN = ("W8MM", "W8B bootreg2", "W8B afterdeath", "W8 afterportdealloc")
def keyed(path):
    d = {}
    order = []
    for raw in open(path):
        l = re.sub(r"id=\d+", "id=N", raw.rstrip("\r\n"))
        if not l.startswith("W8"):
            continue
        parts = l.split(" ")
        k = " ".join(parts[:2]) if len(parts) > 1 else parts[0]
        if k not in d:
            order.append(k)
        d[k] = l
    return d, order
def main():
    host, horder = keyed(sys.argv[1])
    guest, gorder = keyed(sys.argv[2])
    bad = []
    known = []
    for k in horder + [x for x in gorder if x not in host]:
        h = host.get(k, "<missing>")
        g = guest.get(k, "<missing>")
        if h == g:
            continue
        if k.startswith(KNOWN):
            known.append((h, g))
        else:
            bad.append((h, g))
    for h, g in known:
        print(f"KNOWN-DIFF host=[{h}] guest=[{g}]")
    for h, g in bad:
        print(f"DIFF host=[{h}] guest=[{g}]")
    print(f"W8COMPARE hostkeys={len(host)} guestkeys={len(guest)} known={len(known)} bad={len(bad)}")
    print("W8COMPARE-PASS" if not bad else "W8COMPARE-FAIL")
    return 0 if not bad else 1
if __name__ == "__main__":
    sys.exit(main())
