#!/bin/sh
# A3 item 2 gate: host-vs-guest CGImageSource/CGImageDestination PNG+JPEG
# round trip.  Compares sizes, bits per component and alpha info; encoded byte
# counts are intentionally not compared (encoders differ).  Takes a boot slot
# unless A3_NO_SLOT=1.
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
cd "$ROOT" || exit 1
BUILD=${BUILD:-$ROOT/../build}
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
SYSROOT=$BUILD/sysroot
OUT=${1:-out/A3-image}
PROBE=tools/tests/A3-image-probe.c

mkdir -p "$OUT"
echo "A3 image: building host probe"
clang -O0 -DA3_HOST -x objective-c -o "$OUT/a3img-host" "$PROBE" \
    -framework CoreGraphics -framework ImageIO -framework CoreFoundation || {
    echo "A3 image FAIL: host probe did not build"; exit 1; }
"$OUT/a3img-host" > "$OUT.host.txt" 2>&1

echo "A3 image: building guest probe into the sysroot"
"$TOOLS/clang" -O0 -x objective-c -mmacos-version-min=10.15 --sysroot=$SDK \
    -F$SYSROOT/System/Library/Frameworks \
    -F$SDK/System/Library/Frameworks/CoreServices.framework/Versions/A/Frameworks \
    -o "$SYSROOT/usr/local/bin/a3imgprobe" "$PROBE" \
    -framework CoreGraphics -framework Foundation -framework CoreFoundation -lobjc || {
    echo "A3 image FAIL: guest probe did not build"; exit 1; }
chmod 755 "$SYSROOT/usr/local/bin/a3imgprobe"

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

free=$(df -g "$ROOT/../.." | awk 'NR==2{print $4}')
if [ "${free:-99}" -lt 10 ]; then sleep 300; fi

echo "A3 image: booting guest (slot $slot)"
sh tools/xnu-boot.sh --boot-args -s \
    --serial-input tools/tests/A3-image-serial.txt \
    --stop-on 'A3IMG-DONE=42' \
    --secs 600 --out "$OUT" > "$OUT/boot.log" 2>&1 || {
        echo "A3 image FAIL: guest boot failed (see $OUT/boot.log)"; exit 1; }

python3 - "$OUT/serial.log" "$OUT.guest.txt" <<'PY'
import sys, re
lines=open(sys.argv[1],errors='replace').read().splitlines()
out,inside=[],False
for line in lines:
    line=line.replace('\r','')
    if 'A3IMG-BEGIN' in line: inside=True
    if inside:
        if re.search(r'IMG (png|jpeg) [A-Z0-9]+=\S+', line): out.append(line.strip())
    if 'A3IMG-END' in line: break
open(sys.argv[2],'w').write('\n'.join(out)+'\n')
PY

python3 - "$OUT.host.txt" "$OUT.guest.txt" <<'PY'
import sys
def parse(p):
    d={}
    for line in open(p):
        parts=line.split()
        if len(parts)>=4 and parts[0]=='IMG':
            for kv in parts[2:]:
                if '=' in kv:
                    k,v=kv.split('=',1); d[parts[1]+'.'+k]=v
    return d
host,guest=parse(sys.argv[1]),parse(sys.argv[2])
keys=[k for k in sorted(host) if not k.endswith('.BYTES')]
bad=[]
print('%-22s %-10s %-10s %s' % ('field','host','guest','result'))
for k in keys:
    h,g=host.get(k),guest.get(k)
    res='PASS' if h==g else 'DIFF'
    if res=='DIFF': bad.append(k)
    print('%-22s %-10s %-10s %s' % (k,h,g,res))
if bad or len(host)!=len(guest):
    print('A3 image FAIL: %d field(s) differ' % len(bad)); sys.exit(1)
print('A3 image PASS: %d/%d metadata fields match host (png+jpeg round trip)' % (len(keys),len(keys)))
PY

# Clean image/firmware artifacts right after reading the boot.
rm -rf "$OUT/root.img" "$OUT/vars.fd" "$OUT/fat" "$OUT/root"
