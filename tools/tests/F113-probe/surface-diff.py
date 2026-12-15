#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
import sys

def parse(path):
    cls = {}
    classes = set()
    with open(path, errors='replace') as f:
        for line in f:
            parts = line.rstrip('\n').split(' ', 3)
            if parts[0] == 'CLASS' and len(parts) >= 2:
                classes.add(parts[1])
            elif parts[0] == 'M' and len(parts) >= 3:
                name, sel = parts[1], parts[2]
                enc = parts[3] if len(parts) > 3 else ''
                cls.setdefault(name, {})[sel] = enc
            elif parts[0] == 'P' and len(parts) >= 3:
                cls.setdefault(parts[1], {})['P:' + parts[2]] = ''
    return classes, cls

host_classes, host = parse(sys.argv[1])
local_classes, local = parse(sys.argv[2])
missing = {}
mismatch = {}
for c in sorted(local_classes):
    if c not in host:
        continue
    hm = host[c]
    lm = local.get(c, {})
    for sel, enc in hm.items():
        if sel.startswith('P:'):
            continue
        if sel not in lm:
            missing.setdefault(c, []).append((sel, enc))
        elif lm[sel] and enc and lm[sel] != enc:
            mismatch.setdefault(c, []).append((sel, enc, lm[sel]))
print('classes local=%d host=%d with-missing=%d with-encoding-mismatch=%d' % (
    len(local_classes), len(host_classes), len(missing), len(mismatch)))
for c in sorted(missing, key=lambda x: (-len(missing[x]), x)):
    print('CLASS %s missing=%d' % (c, len(missing[c])))
    for sel, enc in sorted(missing[c]):
        print('  M %s %s' % (sel, enc))
for c in sorted(mismatch, key=lambda x: (-len(mismatch[x]), x)):
    print('ENC-MISMATCH %s n=%d' % (c, len(mismatch[c])))
    for sel, henc, lenc in sorted(mismatch[c]):
        print('  M %s host=%s local=%s' % (sel, henc, lenc))
