#!/bin/sh
# W4 item 4 gate: compile tools/tests/w4-cgs-probe.c unchanged for the macOS
# host and the ravynOS guest, boot the guest, and require every deterministic
# line to match.  A mismatch prints the differing keys (never a guessed cause).
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
cd "$ROOT" || exit 1
BUILD=${BUILD:-$ROOT/../build}
SRCKEY=/Users/ariya/Documents/ravyn-os-test/ravynos
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
SYSROOT=$BUILD/sysroot
# OUT must not be exported: tools/bootloader/build.sh reads $OUT as the path
# for BOOTX64.EFI.  Use a positional argument for a worktree-unique out dir.
OUT=${1:-${OUT:-out/W4-probe}}
PROBE=tools/tests/w4-cgs-probe.c

mkdir -p "$OUT"
echo "W4 probe: building host probe"
clang -O0 -o "$OUT/w4probe-host" "$PROBE" \
    -framework CoreGraphics -framework CoreFoundation || {
    echo "W4 probe FAIL: host probe did not build"; exit 1; }
# xnu-boot.sh wipes --out before booting, so keep the host reference outside it.
"$OUT/w4probe-host" > "$OUT.host.txt" 2>&1

echo "W4 probe: building guest probe into the sysroot"
"$TOOLS/clang" -O0 -mmacos-version-min=10.15 --sysroot=$SDK \
    -F$SYSROOT/System/Library/Frameworks \
    -o "$SYSROOT/usr/local/bin/w4cgprobe" "$PROBE" \
    -framework CoreGraphics -framework CoreFoundation || {
    echo "W4 probe FAIL: guest probe did not build"; exit 1; }
chmod 755 "$SYSROOT/usr/local/bin/w4cgprobe"

# A QEMU boot is a shared resource.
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

echo "W4 probe: booting guest (slot $slot)"
sh tools/xnu-boot.sh --boot-args -s \
    --serial-input tools/tests/w4-cgs-probe-serial.txt \
    --stop-on 'W4-PROBE-DONE=42' \
    --secs 600 --out "$OUT" > "$OUT/boot.log" 2>&1 || {
        echo "W4 probe FAIL: guest boot failed (see $OUT/boot.log)"; exit 1; }

# Extract probe lines from serial.log (between BEGIN and END), ignoring the
# echoed serial commands.  The guest has no head/tail/grep, but the host does.
python3 - "$OUT/serial.log" "$OUT/guest.txt" <<'PY'
import sys, re
src, dst = sys.argv[1], sys.argv[2]
lines = open(src, errors='replace').read().splitlines()
out, inside = [], False
for line in lines:
    line = line.replace('\r', '')
    if 'W4-PROBE-BEGIN' in line:
        inside = True
    if inside:
        # The serial echo of the next command can interleave with the first
        # probe line; pick the key=value pair out of anywhere in the line.
        m = re.search(r'[A-Z][A-Z0-9_]*=[^\r\n]*', line)
        if m:
            out.append(m.group(0).strip())
    if 'W4-PROBE-END' in line:
        break
open(dst, 'w').write('\n'.join(out) + '\n')
PY

# Compare only lines the host emitted (the deterministic ones).
python3 - "$OUT.host.txt" "$OUT/guest.txt" <<'PY'
import sys
host = {}
for line in open(sys.argv[1]):
    if '=' in line and not line.startswith('#'):
        k, v = line.rstrip('\n').split('=', 1)
        host[k] = v
guest = {}
for line in open(sys.argv[2]):
    if '=' in line:
        k, v = line.rstrip('\n').split('=', 1)
        guest[k] = v
bad = []
for k in sorted(host):
    if k not in guest:
        bad.append(f'{k}: guest line missing')
    elif guest[k] != host[k]:
        bad.append(f'{k}: host={host[k]} guest={guest[k]}')
if bad:
    print('W4 probe FAIL: mismatches:')
    for b in bad: print('  ' + b)
    sys.exit(1)
print('W4 probe PASS: %d deterministic lines match host' % len(host))
PY
