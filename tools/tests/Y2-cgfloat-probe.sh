#!/bin/sh
# Y2 item 0 gate: compile tools/tests/Y2-cgfloat-probe.c unchanged for the
# macOS host and the ravynOS guest, require every deterministic line to match.
# The ABI sizes are the point: CGFloat=double, CGRect=32 bytes on 64-bit.
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
cd "$ROOT" || exit 1
BUILD=${BUILD:-$ROOT/../build}
SRCKEY=/Users/ariya/Documents/ravyn-os-test/ravynos
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
SYSROOT=$BUILD/sysroot
OUT=${1:-out/Y2-cgfloat}
PROBE=tools/tests/Y2-cgfloat-probe.c

mkdir -p "$OUT"
echo "Y2 cgfloat: building host probe"
clang -O0 -o "$OUT/y2cgf-host" "$PROBE" \
    -framework CoreGraphics -framework CoreFoundation || {
    echo "Y2 cgfloat FAIL: host probe did not build"; exit 1; }
"$OUT/y2cgf-host" > "$OUT.host.txt" 2>&1

echo "Y2 cgfloat: building guest probe into the sysroot"
"$TOOLS/clang" -O0 -mmacos-version-min=10.15 --sysroot=$SDK \
    -F$SYSROOT/System/Library/Frameworks \
    -o "$SYSROOT/usr/local/bin/y2cgfprobe" "$PROBE" \
    -framework CoreGraphics -framework CoreFoundation || {
    echo "Y2 cgfloat FAIL: guest probe did not build"; exit 1; }
chmod 755 "$SYSROOT/usr/local/bin/y2cgfprobe"

COORD=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")/coord
if [ "${Y2_NO_SLOT:-0}" = 1 ]; then
    slot=shared
    cleanup() { :; }
else
    slot=""
    until { if mkdir "$COORD/bootslot.1" 2>/dev/null; then slot=1;
           elif mkdir "$COORD/bootslot.2" 2>/dev/null; then slot=2;
           elif mkdir "$COORD/bootslot.3" 2>/dev/null; then slot=3; fi
           [ -n "$slot" ]; } do sleep 20; done
    echo Y2 > "$COORD/bootslot.$slot/owner"
    cleanup() { rm -f "$COORD/bootslot.$slot/owner"; rmdir "$COORD/bootslot.$slot" 2>/dev/null || true; }
fi
trap cleanup EXIT INT TERM

echo "Y2 cgfloat: booting guest (slot $slot)"
sh tools/xnu-boot.sh --boot-args -s \
    --serial-input tools/tests/Y2-cgfloat-serial.txt \
    --stop-on 'Y2-CGFLOAT-DONE=42' \
    --secs 600 --out "$OUT" > "$OUT/boot.log" 2>&1 || {
        echo "Y2 cgfloat FAIL: guest boot failed (see $OUT/boot.log)"; exit 1; }

python3 - "$OUT/serial.log" "$OUT.guest.txt" <<'PY'
import sys, re
src, dst = sys.argv[1], sys.argv[2]
lines = open(src, errors='replace').read().splitlines()
out, inside = [], False
for line in lines:
    line = line.replace('\r', '')
    if 'Y2CGF-BEGIN' in line:
        inside = True
    if inside:
        m = re.search(r'[A-Z][A-Z0-9_]*=[^\r\n]*', line)
        if m:
            out.append(m.group(0).strip())
    if 'Y2CGF-END' in line:
        break
open(dst, 'w').write('\n'.join(out) + '\n')
PY

python3 - "$OUT.host.txt" "$OUT.guest.txt" <<'PY'
import sys
def parse(path):
    d = {}
    for line in open(path):
        if '=' in line and not line.startswith('#'):
            k, v = line.rstrip('\n').split('=', 1)
            d[k] = v.strip()
    return d
host, guest = parse(sys.argv[1]), parse(sys.argv[2])
bad = []
for k in sorted(host):
    if k not in guest:
        bad.append(f'{k}: guest line missing')
    elif guest[k] != host[k]:
        bad.append(f'{k}: host={host[k]} guest={guest[k]}')
if bad:
    print('Y2 cgfloat FAIL: mismatches:')
    for b in bad: print('  ' + b)
    sys.exit(1)
expect = {
    'CGFLOAT_SIZEOF': '8', 'CGPOINT_SIZEOF': '16', 'CGSIZE_SIZEOF': '16',
    'CGRECT_SIZEOF': '32', 'CGAFFINE_SIZEOF': '48',
    'CGFLOAT_IS_DOUBLE': '1', 'CGFLOAT_DEFINED': '1',
    'CGFLOAT_MIN_IS_DBL': '1', 'ROUNDTRIP': '1', 'PRECISION': '1',
}
for k, v in expect.items():
    if host.get(k) != v:
        bad.append(f'{k}: expected {v}, host={host.get(k)}')
if bad:
    print('Y2 cgfloat FAIL:')
    for b in bad: print('  ' + b)
    sys.exit(1)
print('Y2 cgfloat PASS: %d deterministic lines match host; CGFloat=8 CGRect=32' % len(host))
PY
