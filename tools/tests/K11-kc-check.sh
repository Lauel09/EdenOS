#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Host-only check of a prelinked arm64 kernelcache: magic, manifest, kernel
# match, no unresolved symbols, 7 library kexts whose exports are all names
# the kernel exports, IOPlatformExpert::metaClass exported.
# Usage: K11-kc-check.sh <sysroot>
set -eu
S=${1:?usage: K11-kc-check.sh <sysroot>}
KC=$S/System/Library/Kernels/kernelcache
KM=$KC.manifest.json
K=$S/System/Library/Kernels/kernel
[ -f "$KC" ] || { echo "K11-kc-check: FAIL missing $KC" >&2; exit 2; }
[ -f "$KM" ] || { echo "K11-kc-check: FAIL missing $KM" >&2; exit 2; }
[ -f "$K" ] || { echo "K11-kc-check: FAIL missing $K" >&2; exit 2; }
magic=$(od -An -tx1 -N4 "$KC" | tr -d ' \n')
[ "$magic" = cffaedfe ] || { echo "K11-kc-check: FAIL magic $magic" >&2; exit 1; }
nm -g "$K" | grep -q '__ZN16IOPlatformExpert9metaClassE' || {
    echo "K11-kc-check: FAIL kernel does not export IOPlatformExpert::metaClass" >&2; exit 1; }
python3 - "$S" "$KM" "$K" <<'EOF'
import json, os, subprocess, sys
s, km, k = sys.argv[1:4]
m = json.load(open(km))
bad = []
if m.get('unresolved'):
    bad.append('unresolved %s' % m['unresolved'])
libs = m.get('library_kexts') or []
if len(m['kexts']) != 27:
    bad.append('kexts %d != 27' % len(m['kexts']))
if len(libs) != 7:
    bad.append('library kexts %d != 7' % len(libs))
kp = m.get('kernel')
if kp and os.path.exists(kp):
    import hashlib
    if hashlib.sha256(open(kp, 'rb').read()).digest() != hashlib.sha256(open(k, 'rb').read()).digest():
        bad.append('manifest kernel %r differs from %r' % (kp, k))
for x in m['kexts'] + libs:
    if not os.path.isdir(x['bundle']):
        bad.append('bundle gone %s' % x['bundle'])
def syms(path):
    import re
    out = subprocess.run(['nm', '-g', path], capture_output=True, text=True).stdout
    keep = set()
    for l in out.splitlines():
        m = re.match(r'^[0-9a-f]+ ([A-Za-z]) (\S+)$', l)
        if m and m.group(1) not in ('U', 'u', 'I', 'i'):
            keep.add(m.group(2))
    return keep
kern = syms(k)
missing = {}
for x in libs:
    b = os.path.join(x['bundle'], 'Contents', 'MacOS', os.path.basename(x['bundle'])[:-5])
    if not os.path.exists(b):
        b = os.path.join(x['bundle'], os.path.basename(x['bundle'])[:-5])
    if not os.path.exists(b):
        bad.append('no library binary %s' % x['bundle'])
        continue
    extra = syms(b) - kern
    if extra:
        missing[x['id']] = len(extra)
if missing:
    bad.append('library exports not in kernel: %s' % missing)
if bad:
    print('K11-kc-check: FAIL ' + '; '.join(bad), file=sys.stderr)
    sys.exit(1)
import hashlib
ksha = hashlib.sha256(open(k, 'rb').read()).hexdigest()
print('K11-kc-check: PASS kexts=%d libs=%d kernel=%s' % (len(m['kexts']), len(libs), ksha[:16]))
EOF
