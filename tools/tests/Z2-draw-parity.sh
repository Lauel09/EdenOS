#!/bin/sh
# Z2 items 1+2 gate: compile Z2-draw-probe.c unchanged for the macOS host and
# the ravynOS guest, require every sampled primitive pixel to match within a
# tolerance.  A per-primitive PASS/DIFF table is printed.  Uses a boot slot if
# Z2_NO_SLOT != 1.
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
cd "$ROOT" || exit 1
BUILD=${BUILD:-$ROOT/../build}
SRCKEY=/Users/ariya/Documents/ravyn-os-test/ravynos
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
SYSROOT=$BUILD/sysroot
OUT=${1:-out/Z2-draw}
PROBE=tools/tests/Z2-draw-probe.c

mkdir -p "$OUT"
echo "Z2 draw: building host probe"
clang -O0 -x objective-c -o "$OUT/z2draw-host" "$PROBE" \
    -framework CoreGraphics -framework CoreFoundation || {
    echo "Z2 draw FAIL: host probe did not build"; exit 1; }
"$OUT/z2draw-host" > "$OUT.host.txt" 2>&1

echo "Z2 draw: building guest probe into the sysroot"
"$TOOLS/clang" -O0 -x objective-c -mmacos-version-min=10.15 --sysroot=$SDK \
    -F$SYSROOT/System/Library/Frameworks \
    -o "$SYSROOT/usr/local/bin/z2drawprobe" "$PROBE" \
    -framework CoreGraphics -framework CoreFoundation -lobjc || {
    echo "Z2 draw FAIL: guest probe did not build"; exit 1; }
chmod 755 "$SYSROOT/usr/local/bin/z2drawprobe"

COORD=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")/coord
if [ "${Z2_NO_SLOT:-0}" = 1 ]; then
    slot=shared
    cleanup() { :; }
else
    slot=""
    until { if mkdir "$COORD/bootslot.1" 2>/dev/null; then slot=1;
           elif mkdir "$COORD/bootslot.2" 2>/dev/null; then slot=2;
           elif mkdir "$COORD/bootslot.3" 2>/dev/null; then slot=3; fi
           [ -n "$slot" ]; } do sleep 20; done
    echo Z2 > "$COORD/bootslot.$slot/owner"
    cleanup() { rm -f "$COORD/bootslot.$slot/owner"; rmdir "$COORD/bootslot.$slot" 2>/dev/null || true; }
fi
trap cleanup EXIT INT TERM

echo "Z2 draw: booting guest (slot $slot)"
sh tools/xnu-boot.sh --boot-args -s \
    --serial-input tools/tests/Z2-draw-serial.txt \
    --stop-on 'Z2DRAW-DONE=42' \
    --secs 600 --out "$OUT" > "$OUT/boot.log" 2>&1 || {
        echo "Z2 draw FAIL: guest boot failed (see $OUT/boot.log)"; exit 1; }

python3 - "$OUT/serial.log" "$OUT.guest.txt" <<'PY'
import sys, re
lines = open(sys.argv[1], errors='replace').read().splitlines()
out, inside = [], False
for line in lines:
    line = line.replace('\r','')
    if 'Z2DRAW-BEGIN' in line: inside = True
    if inside:
        m = re.search(r'PRIM [A-Za-z0-9_]+ -?\d+ -?\d+ -?\d+ -?\d+', line)
        if m: out.append(m.group(0))
    if 'Z2DRAW-END' in line: break
open(sys.argv[2],'w').write('\n'.join(out)+'\n')
PY

python3 - "$OUT.host.txt" "$OUT.guest.txt" <<'PY'
import sys
def parse(path):
    d={}
    for line in open(path):
        parts=line.split()
        if len(parts)==6 and parts[0]=='PRIM':
            d[parts[1]]=tuple(int(x) for x in parts[2:])
    return d
host,guest=parse(sys.argv[1]),parse(sys.argv[2])
tol=12
bad=[]
print('%-20s %-16s %-16s %s' % ('primitive','host','guest','result'))
for name in sorted(host):
    h,g=host[name],guest.get(name)
    if g is None:
        res='MISSING'; bad.append(name)
    elif all(abs(a-b)<=tol for a,b in zip(h,g)):
        res='PASS'
    else:
        res='DIFF'; bad.append(name)
    print('%-20s %-16s %-16s %s' % (name,str(h),str(g),res))
if len(guest)!=len(host):
    print('Z2 draw FAIL: guest emitted %d primitives, host %d' % (len(guest),len(host)))
    sys.exit(1)
if bad:
    print('Z2 draw FAIL: %d primitive(s) differ: %s' % (len(bad),', '.join(bad)))
    sys.exit(1)
print('Z2 draw PASS: %d/%d primitives match host (tolerance %d)' % (len(host),len(host),tol))
PY
