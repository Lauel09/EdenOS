#!/bin/sh
# W4 item 6 gate: compile tools/tests/w4-windowinfo-probe.m for host and guest,
# boot the guest, and require the exported CGWindow key strings and API
# validity to match Apple's.  Window counts are intentionally not compared.
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
cd "$ROOT" || exit 1
BUILD=${BUILD:-$ROOT/../build}
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
SYSROOT=$BUILD/sysroot
OUT=${OUT:-out/W4-wininfo}
PROBE=tools/tests/w4-windowinfo-probe.m

mkdir -p "$OUT"
echo "W4 windowinfo: building host probe"
clang -O0 -o "$OUT/host" "$PROBE" -framework CoreGraphics -framework CoreFoundation || {
    echo "W4 windowinfo FAIL: host probe did not build"; exit 1; }
# xnu-boot.sh wipes --out before booting, so keep the host reference outside it.
"$OUT/host" > "$OUT.host.txt" 2>&1

echo "W4 windowinfo: building guest probe"
"$TOOLS/clang" -O0 -mmacos-version-min=10.15 --sysroot=$SDK \
    -F$SYSROOT/System/Library/Frameworks -o "$SYSROOT/usr/local/bin/w4winprobe" \
    "$PROBE" -framework CoreGraphics -framework CoreFoundation || {
    echo "W4 windowinfo FAIL: guest probe did not build"; exit 1; }
chmod 755 "$SYSROOT/usr/local/bin/w4winprobe"

# Worktree root is $RT/wt/W4/ravynos (two levels below $RT); the main
# checkout is $RT/ravynos (one level below $RT).
COORD=$ROOT/../coord
[ -d "$COORD" ] || COORD=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")/coord
if [ "${W4_NO_SLOT:-0}" = 1 ]; then
    slot=shared
    cleanup() { :; }
else
    slot=""
    until { if mkdir "$COORD/bootslot.1" 2>/dev/null; then slot=1;
           elif mkdir "$COORD/bootslot.2" 2>/dev/null; then slot=2; fi
           [ -n "$slot" ]; } do sleep 20; done
    echo W4 > "$COORD/bootslot.$slot/owner"
    cleanup() { rm -f "$COORD/bootslot.$slot/owner"; rmdir "$COORD/bootslot.$slot" 2>/dev/null || true; }
fi
trap cleanup EXIT INT TERM

echo "W4 windowinfo: booting guest (slot $slot)"
sh tools/xnu-boot.sh --boot-args -s \
    --serial-input tools/tests/w4-windowinfo-serial.txt \
    --stop-on 'W4-WIN-DONE=42' \
    --secs 600 --out "$OUT" > "$OUT/boot.log" 2>&1 || {
        echo "W4 windowinfo FAIL: guest boot failed (see $OUT/boot.log)"; exit 1; }

python3 - "$OUT/serial.log" "$OUT/guest.txt" <<'PY'
import sys, re
src, dst = sys.argv[1], sys.argv[2]
inside, out = False, []
for line in open(src, errors='replace'):
    line = line.replace('\r', '')
    if 'W4-WIN-BEGIN' in line: inside = True
    if inside:
        # The serial echo of the next command can interleave with the first
        # probe line; pick the key=value pair out of anywhere in the line.
        m = re.search(r'[A-Z][A-Z0-9_]*=[^\r\n]*', line)
        if m: out.append(m.group(0).strip())
    if 'W4-WIN-END' in line: break
open(dst, 'w').write('\n'.join(out) + '\n')
PY
python3 - "$OUT.host.txt" "$OUT/guest.txt" <<'PY'
import sys
host = dict(l.rstrip('\n').split('=', 1) for l in open(sys.argv[1]) if '=' in l)
guest = dict(l.rstrip('\n').split('=', 1) for l in open(sys.argv[2]) if '=' in l)
bad = []
for k in sorted(host):
    if guest.get(k) != host[k]:
        bad.append(f'{k}: host={host[k]} guest={guest.get(k, "<missing>")}')
if bad:
    print('W4 windowinfo FAIL: mismatches:')
    for b in bad: print('  ' + b)
    sys.exit(1)
print('W4 windowinfo PASS: %d key/validity lines match host' % len(host))
PY
