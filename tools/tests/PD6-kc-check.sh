#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Host-only check of a prelinked kernelcache: magic, manifest, kernel match,
# no unresolved symbols, PD kexts present, IOPlatformExpert::metaClass exported.
# Usage: PD6-kc-check.sh <sysroot>
set -eu
S=${1:?usage: PD6-kc-check.sh <sysroot>}
KC=$S/System/Library/Kernels/kernelcache
KM=$KC.manifest.json
K=$S/System/Library/Kernels/kernel
[ -f "$KC" ] || { echo "PD6-kc-check: FAIL missing $KC" >&2; exit 2; }
[ -f "$KM" ] || { echo "PD6-kc-check: FAIL missing $KM" >&2; exit 2; }
[ -f "$K" ] || { echo "PD6-kc-check: FAIL missing $K" >&2; exit 2; }
magic=$(od -An -tx1 -N4 "$KC" | tr -d ' \n')
[ "$magic" = cffaedfe ] || { echo "PD6-kc-check: FAIL magic $magic" >&2; exit 1; }
nm -g "$K" | grep -q '__ZN16IOPlatformExpert9metaClassE' || {
    echo "PD6-kc-check: FAIL kernel does not export IOPlatformExpert::metaClass" >&2; exit 1; }
python3 - "$S" "$KM" "$K" <<'EOF'
import hashlib, json, os, sys
s, km, k = sys.argv[1:4]
m = json.load(open(km))
want = ['org.puredarwin.kpi.freebsd', 'org.puredarwin.driver.PDArmPCI',
        'org.puredarwin.driver.PDEcamPCI', 'org.puredarwin.pd6.probe',
        'org.puredarwin.driver.IOVirtIOBlock']
ids = [x['id'] for x in m['kexts']]
bad = []
missing = [w for w in want if w not in ids]
if missing:
    bad.append('missing kexts %s' % missing)
if m.get('unresolved'):
    bad.append('unresolved %s' % m['unresolved'])
def sha(path):
    return hashlib.sha256(open(path, 'rb').read()).hexdigest()

kp = m.get('kernel')
if kp and os.path.exists(kp) and sha(kp) != sha(k):
    bad.append('manifest kernel %r differs from %r' % (kp, k))
def installed(i):
    return os.path.isdir(os.path.join(s, 'System/Library/Extensions', i + '.kext'))
gone = [x['id'] for x in m['kexts']
        if not os.path.isdir(x['bundle']) and not installed(x['id'])]
if gone:
    bad.append('bundle gone %s' % gone)
if bad:
    print('PD6-kc-check: FAIL ' + '; '.join(bad), file=sys.stderr)
    sys.exit(1)
ksha = hashlib.sha256(open(k, 'rb').read()).hexdigest()
print('PD6-kc-check: PASS kexts=%d libs=%d kernel=%s' % (len(ids), len(m['library_kexts']), ksha[:16]))
EOF
