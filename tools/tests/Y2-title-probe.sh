#!/bin/sh
# Y2 item 2 gate: title/property error paths must match the host, and the
# guest's set/copy cache must round-trip CFString values.
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
cd "$ROOT" || exit 1
BUILD=${BUILD:-$ROOT/../build}
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
SYSROOT=$BUILD/sysroot
OUT=${1:-out/Y2-title}
PROBE=tools/tests/Y2-title-probe.c

mkdir -p "$OUT"
echo "Y2 title: building host probe"
clang -O0 -o "$OUT/y2title-host" "$PROBE" -framework CoreGraphics -framework CoreFoundation || {
    echo "Y2 title FAIL: host probe did not build"; exit 1; }
"$OUT/y2title-host" > "$OUT.host.txt" 2>&1

echo "Y2 title: building guest probe into the sysroot"
"$TOOLS/clang" -O0 -mmacos-version-min=10.15 --sysroot=$SDK \
    -F$SYSROOT/System/Library/Frameworks \
    -o "$SYSROOT/usr/local/bin/y2titleprobe" "$PROBE" \
    -framework CoreGraphics -framework CoreFoundation || {
    echo "Y2 title FAIL: guest probe did not build"; exit 1; }
chmod 755 "$SYSROOT/usr/local/bin/y2titleprobe"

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

echo "Y2 title: booting guest (slot $slot)"
sh tools/xnu-boot.sh --boot-args -s \
    --serial-input tools/tests/Y2-title-serial.txt \
    --stop-on 'Y2-TITLE-DONE=42' \
    --secs 600 --out "$OUT" > "$OUT/boot.log" 2>&1 || {
        echo "Y2 title FAIL: guest boot failed (see $OUT/boot.log)"; exit 1; }

python3 - "$OUT/serial.log" "$OUT.guest.txt" <<'PY'
import sys, re
lines = open(sys.argv[1], errors='replace').read().splitlines()
out, inside = [], False
for line in lines:
    line = line.replace('\r', '')
    if 'Y2TITLE-BEGIN' in line: inside = True
    if inside:
        # Values may contain spaces (a title); stop at the next KEY= or EOL.
        for m in re.finditer(r'\b(ERR_[A-Z0-9_]+|FUNC_[A-Z0-9_]+)=(.*?)(?=\s+[A-Z][A-Z0-9_]*=|$)', line):
            out.append(m.group(1) + '=' + m.group(2).strip())
    if 'Y2TITLE-END' in line: break
open(sys.argv[2], 'w').write('\n'.join(out) + '\n')
PY

python3 - "$OUT.host.txt" "$OUT.guest.txt" <<'PY'
import sys
def parse(p):
    d = {}
    for line in open(p):
        if '=' in line:
            k, v = line.rstrip('\n').split('=', 1)
            d[k] = v.strip()
    return d
host, guest = parse(sys.argv[1]), parse(sys.argv[2])
bad = []
for k in sorted(k for k in host if k.startswith('ERR_')):
    if guest.get(k) != host[k]:
        bad.append(f'{k}: host={host[k]} guest={guest.get(k)}')
expect = {
    'ERR_CID_VALID':'1', 'ERR_SET_BAD':'1000', 'ERR_SET_NULL_BAD':'1000',
    'ERR_COPY_BAD':'1000', 'ERR_SETPROP_BAD':'1000', 'ERR_COPYPROP_BAD':'1000',
    'FUNC_SET':'0', 'FUNC_COPY_RC':'0', 'FUNC_TITLE':'Y2 Test Title',
    'FUNC_SETPROP':'0', 'FUNC_COPYPROP_RC':'0', 'FUNC_PROP':'y2.value',
    'FUNC_BADKEY_RC':'0', 'FUNC_BADKEY_NULL':'1',
    'FUNC_SET_NULL':'0', 'FUNC_TITLE_AFTER_NULL':'none',
}
for k, v in expect.items():
    if guest.get(k) != v:
        bad.append(f'{k}: expected {v}, guest={guest.get(k)}')
if bad:
    print('Y2 title FAIL:')
    for b in bad: print('  ' + b)
    sys.exit(1)
print('Y2 title PASS: %d host error paths match; guest title/property round-trip OK' %
      sum(1 for k in host if k.startswith('ERR_')))
PY
