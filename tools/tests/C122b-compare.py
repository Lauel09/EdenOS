#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# C122b: per-check host-vs-guest diff of C122b-probe output. A diff that is
# not a listed variant is a hard failure; every variant carries its reason.
# Usage: C122b-compare.py HOST GUEST
import sys

# (key, host value, guest value) -> reason. Only add entries observed in a
# real BULKTEST result, with the specific reason.
VARIANTS = {}


def load(path):
    vals, order = {}, []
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
hard = variants = 0
for k in horder:
    if k not in guest:
        print(f'MISSING guest {k} (host {host[k]})')
        hard += 1
    elif guest[k] != host[k]:
        why = VARIANTS.get((k, host[k], guest[k]))
        if why:
            print(f'VARIANT {k}: host={host[k]} guest={guest[k]} ({why})')
            variants += 1
        else:
            print(f'DIFF {k}: host={host[k]} guest={guest[k]}')
            hard += 1
for k in gorder:
    if k not in host:
        why = VARIANTS.get((k, '<absent>', guest[k]))
        if why:
            print(f'VARIANT extra {k}={guest[k]} ({why})')
            variants += 1
        else:
            print(f'EXTRA guest {k}={guest[k]}')
            hard += 1
print(f'C122B-COMPARE hard-diffs={hard} variants={variants} hostlines={len(horder)} guestlines={len(gorder)}')
sys.exit(1 if hard else 0)
