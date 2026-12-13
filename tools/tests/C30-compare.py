#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""C30: diff the host golden probe output against the guest serial capture.

The serial log may hold several probe runs (one per req probe line); only the
first C30-BEGIN..C30-PROBE-DONE block is compared.
"""
import sys

def lines(path):
    out = []
    with open(path, "rb") as f:
        text = f.read().decode("utf-8", "replace")
    for raw in text.split("\n"):
        s = raw.rstrip("\r")
        if s.startswith("C30-"):
            out.append(s)
    return out

def first_block(seq):
    try:
        b = seq.index("C30-BEGIN")
    except ValueError:
        b = 0
    out = []
    for s in seq[b:]:
        out.append(s)
        if s.startswith("C30-PROBE-DONE"):
            break
    return out

host = first_block(lines(sys.argv[1]))
guest = first_block(lines(sys.argv[2]))
diffs = 0
for i in range(max(len(host), len(guest))):
    h = host[i] if i < len(host) else "<missing>"
    g = guest[i] if i < len(guest) else "<missing>"
    if h != g:
        diffs += 1
        print(f"C30-DIFF {i}: host={h!r} guest={g!r}")
print("C30-COMPARE hard-diffs=%d hostlines=%d guestlines=%d" % (diffs, len(host), len(guest)))
sys.exit(1 if diffs else 0)
