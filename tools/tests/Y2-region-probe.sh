#!/bin/sh
# Y2 item 1 gate: host-vs-guest CGS region probe.  Regions are pure data, so
# every result (return codes, bounds, rect counts, enumeration order, boundary
# membership) must match the host exactly.
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
cd "$ROOT" || exit 1
BUILD=${BUILD:-$ROOT/../build}
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
SYSROOT=$BUILD/sysroot
OUT=${1:-out/Y2-region}
PROBE=tools/tests/Y2-region-probe.c

mkdir -p "$OUT"
echo "Y2 regions: building host probe"
clang -O0 -o "$OUT/y2reg-host" "$PROBE" -framework CoreGraphics -framework CoreFoundation || {
    echo "Y2 regions FAIL: host probe did not build"; exit 1; }
"$OUT/y2reg-host" > "$OUT.host.txt" 2>&1

echo "Y2 regions: building guest probe into the sysroot"
"$TOOLS/clang" -O0 -mmacos-version-min=10.15 --sysroot=$SDK \
    -F$SYSROOT/System/Library/Frameworks \
    -o "$SYSROOT/usr/local/bin/y2regprobe" "$PROBE" \
    -framework CoreGraphics -framework CoreFoundation || {
    echo "Y2 regions FAIL: guest probe did not build"; exit 1; }
chmod 755 "$SYSROOT/usr/local/bin/y2regprobe"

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

echo "Y2 regions: booting guest (slot $slot)"
sh tools/xnu-boot.sh --boot-args -s \
    --serial-input tools/tests/Y2-region-serial.txt \
    --stop-on 'Y2-REGION-DONE=42' \
    --secs 600 --out "$OUT" > "$OUT/boot.log" 2>&1 || {
        echo "Y2 regions FAIL: guest boot failed (see $OUT/boot.log)"; exit 1; }

python3 - "$OUT/serial.log" "$OUT.guest.txt" <<'PY'
import sys, re
src, dst = sys.argv[1], sys.argv[2]
lines = open(src, errors='replace').read().splitlines()
out, inside = [], False
for line in lines:
    line = line.replace('\r', '')
    if 'Y2REG-BEGIN' in line:
        inside = True
    if inside:
        # Several deterministic keys can share one serial line.
        for m in re.finditer(r'\b([A-Z][A-Z0-9_]*)=([^\s\r\n]+)', line):
            out.append(m.group(1) + '=' + m.group(2))
    if 'Y2REG-END' in line:
        break
open(dst, 'w').write('\n'.join(out) + '\n')
PY

python3 - "$OUT.host.txt" "$OUT.guest.txt" <<'PY'
import sys, re
def parse(path):
    d = {}
    for line in open(path):
        if line.startswith('Y2REG-') or line.startswith('#'): continue
        for k, v in re.findall(r'\b([A-Z][A-Z0-9_]*)=([^\s\r\n]+)', line):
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
    print('Y2 regions FAIL: mismatches:')
    for b in bad: print('  ' + b)
    sys.exit(1)
print('Y2 regions PASS: %d deterministic lines match host' % len(host))
PY
