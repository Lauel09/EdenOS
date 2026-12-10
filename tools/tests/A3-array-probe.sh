#!/bin/sh
# A3 item 1 gate: compile tools/tests/A3-array-probe.c unchanged for the macOS
# host and the ravynOS guest, require every COLOR/XFORM line to match exactly
# and the dash-geometry observation to agree within a small pixel tolerance.
# Takes a shared boot slot unless A3_NO_SLOT=1.
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
cd "$ROOT" || exit 1
BUILD=${BUILD:-$ROOT/../build}
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
SYSROOT=$BUILD/sysroot
OUT=${1:-out/A3-array}
PROBE=tools/tests/A3-array-probe.c

mkdir -p "$OUT"
echo "A3 array: building host probe"
clang -O0 -x objective-c -o "$OUT/a3arr-host" "$PROBE" \
    -framework CoreGraphics -framework CoreFoundation || {
    echo "A3 array FAIL: host probe did not build"; exit 1; }
"$OUT/a3arr-host" > "$OUT.host.txt" 2>&1

echo "A3 array: building guest probe into the sysroot"
"$TOOLS/clang" -O0 -x objective-c -mmacos-version-min=10.15 --sysroot=$SDK \
    -F$SYSROOT/System/Library/Frameworks \
    -o "$SYSROOT/usr/local/bin/a3arrprobe" "$PROBE" \
    -framework CoreGraphics -framework CoreFoundation || {
    echo "A3 array FAIL: guest probe did not build"; exit 1; }
chmod 755 "$SYSROOT/usr/local/bin/a3arrprobe"

COORD=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")/coord
if [ "${A3_NO_SLOT:-0}" = 1 ]; then
    slot=shared
    cleanup() { :; }
else
    slot=""
    until { if mkdir "$COORD/bootslot.1" 2>/dev/null; then slot=1;
           elif mkdir "$COORD/bootslot.2" 2>/dev/null; then slot=2;
           elif mkdir "$COORD/bootslot.3" 2>/dev/null; then slot=3; fi
           [ -n "$slot" ]; } do sleep 20; done
    echo A3 > "$COORD/bootslot.$slot/owner"
    cleanup() { rm -f "$COORD/bootslot.$slot/owner"; rmdir "$COORD/bootslot.$slot" 2>/dev/null || true; }
fi
trap cleanup EXIT INT TERM

# Disk guard: clean our own outputs before the boot if the shared volume is low.
free=$(df -g "$ROOT/../.." | awk 'NR==2{print $4}')
if [ "${free:-99}" -lt 10 ]; then sleep 300; fi

echo "A3 array: booting guest (slot $slot)"
sh tools/xnu-boot.sh --boot-args -s \
    --serial-input tools/tests/A3-array-serial.txt \
    --stop-on 'A3ARR-DONE=42' \
    --secs 600 --out "$OUT" > "$OUT/boot.log" 2>&1 || {
        echo "A3 array FAIL: guest boot failed (see $OUT/boot.log)"; exit 1; }

python3 - "$OUT/serial.log" "$OUT.guest.txt" <<'PY'
import sys
lines=open(sys.argv[1],errors='replace').read().splitlines()
out,inside=[],False
for line in lines:
    line=line.replace('\r','')
    if 'A3ARR-BEGIN' in line: inside=True
    if inside and (line.startswith('COLOR ') or line.startswith('XFORM ') or line.startswith('DASH ') or line.startswith('SOLID ') or line.startswith('GRAD')):
        out.append(line.strip())
    if 'A3ARR-END' in line: break
open(sys.argv[2],'w').write('\n'.join(out)+'\n')
PY

python3 - "$OUT.host.txt" "$OUT.guest.txt" <<'PY'
import sys,re
def parse(p):
    d={}
    for line in open(p):
        parts=line.strip().split()
        if not parts: continue
        if parts[0]=='COLOR' and len(parts)>1:
            key='COLOR.'+parts[1]
        else:
            key=parts[0]
        if key in ('A3ARR-BEGIN','A3ARR-END'): continue
        d[key]=line.strip()
    return d
host,guest=parse(sys.argv[1]),parse(sys.argv[2])
bad=[]
for k in sorted(host):
    if k not in guest:
        bad.append(f'{k}: guest line missing'); continue
    h,g=host[k],guest[k]
    if k in ('DASH','SOLID'):
        # dash rasterisation can differ by a pixel at the endpoints between
        # Apple and Onyx2D; compare the run count exactly and ink within 2 px.
        hv=dict(x.split('=') for x in h.split() if '=' in x)
        gv=dict(x.split('=') for x in g.split() if '=' in x)
        if hv.get('runs')!=gv.get('runs') or abs(int(hv.get('ink',0))-int(gv.get('ink',0)))>2:
            bad.append(f'{k}: host={h} guest={g}')
    elif h!=g:
        bad.append(f'{k}: host={h} guest={g}')
if bad:
    print('A3 array FAIL: mismatches:')
    for b in bad: print('  '+b)
    sys.exit(1)
print('A3 array PASS: %d observations match host (colors, xform, dash)' % len(host))
PY

# Clean image/firmware artifacts right after reading the boot.
rm -rf "$OUT/root.img" "$OUT/vars.fd" "$OUT/fat" "$OUT/root"
