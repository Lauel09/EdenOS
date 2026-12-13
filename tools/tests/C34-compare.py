#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# C34: per-check host-vs-guest diff of C34-probe output.
import sys

def load(path):
    vals = {}
    order = []
    for line in open(path, errors='replace'):
        line = line.rstrip('\n')
        if '=' not in line:
            continue
        k, v = line.split('=', 1)
        vals[k] = v
        order.append(k)
    return vals, order

host, horder = load(sys.argv[1])
guest, gorder = load(sys.argv[2])
hard = 0
for k in horder:
    if k not in guest:
        print(f'MISSING guest {k} (host {host[k]})')
        hard += 1
    elif guest[k] != host[k]:
        print(f'DIFF {k}: host={host[k]} guest={guest[k]}')
        hard += 1
soft = [k for k in gorder if k not in host]
for k in soft:
    print(f'EXTRA guest {k}={guest[k]}')
# BAD/ok checks are already values; count them too
print(f'C34-COMPARE hard-diffs={hard} hostlines={len(horder)} guestlines={len(gorder)}')
sys.exit(1 if hard else 0)
