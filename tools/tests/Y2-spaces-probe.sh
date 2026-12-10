#!/bin/sh
# Y2 item 3 gate: one-space key set and value types must match the host.
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
cd "$ROOT" || exit 1
BUILD=${BUILD:-$ROOT/../build}
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
SYSROOT=$BUILD/sysroot
OUT=${1:-out/Y2-spaces}
PROBE=tools/tests/Y2-spaces-probe.c

mkdir -p "$OUT"
echo "Y2 spaces: building host probe"
clang -O0 -o "$OUT/y2spaces-host" "$PROBE" -framework CoreGraphics -framework CoreFoundation || {
    echo "Y2 spaces FAIL: host probe did not build"; exit 1; }
"$OUT/y2spaces-host" > "$OUT.host.txt" 2>&1

echo "Y2 spaces: building guest probe into the sysroot"
"$TOOLS/clang" -O0 -mmacos-version-min=10.15 --sysroot=$SDK \
    -F$SYSROOT/System/Library/Frameworks \
    -o "$SYSROOT/usr/local/bin/y2spacesprobe" "$PROBE" \
    -framework CoreGraphics -framework CoreFoundation || {
    echo "Y2 spaces FAIL: guest probe did not build"; exit 1; }
chmod 755 "$SYSROOT/usr/local/bin/y2spacesprobe"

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

echo "Y2 spaces: booting guest (slot $slot)"
sh tools/xnu-boot.sh --boot-args -s \
    --serial-input tools/tests/Y2-spaces-serial.txt \
    --stop-on 'Y2-SPACES-DONE=42' \
    --secs 600 --out "$OUT" > "$OUT/boot.log" 2>&1 || {
        echo "Y2 spaces FAIL: guest boot failed (see $OUT/boot.log)"; exit 1; }

python3 - "$OUT/serial.log" "$OUT.guest.txt" <<'PY'
import sys, re
lines = open(sys.argv[1], errors='replace').read().splitlines()
out, inside = [], False
for line in lines:
    line = line.replace('\r', '')
    if 'Y2SP-BEGIN' in line: inside = True
    if inside:
        m = re.match(r'^\s*(SP_[A-Za-z0-9_ ]+)=(.*)$', line)
        if m: out.append(m.group(1) + '=' + m.group(2).strip())
    if 'Y2SP-END' in line: break
open(sys.argv[2], 'w').write('\n'.join(out) + '\n')
PY

python3 - "$OUT.host.txt" "$OUT.guest.txt" <<'PY'
import sys
def parse(p):
    d = {}
    for line in open(p):
        if line.startswith('Y2SP-'): continue
        k, v = line.rstrip('\n').split('=', 1)
        d[k.strip()] = v.strip()
    return d
host, guest = parse(sys.argv[1]), parse(sys.argv[2])
bad = []
for k in sorted(host):
    if k not in guest: bad.append(f'{k}: guest line missing')
    elif guest[k] != host[k]: bad.append(f'{k}: host={host[k]} guest={guest[k]}')
if bad:
    print('Y2 spaces FAIL: mismatches:')
    for b in bad: print('  ' + b)
    sys.exit(1)
print('Y2 spaces PASS: %d deterministic key/type/value lines match host' % len(host))
PY
