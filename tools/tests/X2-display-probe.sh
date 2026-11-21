#!/bin/sh
# X2 item 3 gate: compile tools/tests/X2-display-probe.c unchanged for the
# macOS host and the ravynOS guest, boot the guest, and require every
# deterministic format/error line to match.  Machine-specific values are
# checked against the guest's 1280x800 framebuffer, not against the host.
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
cd "$ROOT" || exit 1
BUILD=${BUILD:-$ROOT/../build}
SRCKEY=/Users/ariya/Documents/ravyn-os-test/ravynos
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
SYSROOT=$BUILD/sysroot
OUT=${OUT:-out/X2-display}
PROBE=tools/tests/X2-display-probe.c

mkdir -p "$OUT"
echo "X2 display: building host probe"
clang -O0 -o "$OUT/x2disp-host" "$PROBE" \
    -framework CoreGraphics -framework CoreFoundation || {
    echo "X2 display FAIL: host probe did not build"; exit 1; }
"$OUT/x2disp-host" > "$OUT.host.txt" 2>&1

echo "X2 display: building guest probe into the sysroot"
"$TOOLS/clang" -O0 -mmacos-version-min=10.15 --sysroot=$SDK \
    -F$SYSROOT/System/Library/Frameworks \
    -o "$SYSROOT/usr/local/bin/x2dispprobe" "$PROBE" \
    -framework CoreGraphics -framework CoreFoundation || {
    echo "X2 display FAIL: guest probe did not build"; exit 1; }
chmod 755 "$SYSROOT/usr/local/bin/x2dispprobe"

# A QEMU boot is a shared resource.  A caller that already holds a slot
# (X2_NO_SLOT=1) can reuse it.
COORD=$ROOT/../coord
[ -d "$COORD" ] || COORD=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")/coord
if [ "${X2_NO_SLOT:-0}" = 1 ]; then
    slot=shared
    cleanup() { :; }
else
    slot=""
    until { if mkdir "$COORD/bootslot.1" 2>/dev/null; then slot=1;
           elif mkdir "$COORD/bootslot.2" 2>/dev/null; then slot=2; fi
           [ -n "$slot" ]; } do sleep 20; done
    echo X2 > "$COORD/bootslot.$slot/owner"
    cleanup() { rm -f "$COORD/bootslot.$slot/owner"; rmdir "$COORD/bootslot.$slot" 2>/dev/null || true; }
fi
trap cleanup EXIT INT TERM

echo "X2 display: booting guest (slot $slot)"
sh tools/xnu-boot.sh --boot-args -s \
    --serial-input tools/tests/X2-display-serial.txt \
    --stop-on 'X2DSP-DONE=42' \
    --secs 600 --out "$OUT" > "$OUT/boot.log" 2>&1 || {
    echo "X2 display FAIL: guest boot failed (see $OUT/boot.log)"; exit 1; }

python3 - "$OUT/serial.log" "$OUT/guest.txt" <<'PY'
import sys, re
src, dst = sys.argv[1], sys.argv[2]
lines = open(src, errors='replace').read().splitlines()
out, inside = [], False
for line in lines:
    line = line.replace('\r', '')
    if 'X2DSP-BEGIN' in line:
        inside = True
    if inside:
        m = re.search(r'DSP_[A-Z0-9_]+=[^\r\n]*', line)
        if m:
            out.append(m.group(0).strip())
    if 'X2DSP-END' in line:
        break
open(dst, 'w').write('\n'.join(out) + '\n')
PY

python3 - "$OUT.host.txt" "$OUT/guest.txt" <<'PY'
import sys
def load(path):
    d = {}
    for line in open(path):
        if '=' in line and not line.startswith('#'):
            k, v = line.rstrip('\n').split('=', 1)
            d[k] = v
    return d
host, guest = load(sys.argv[1]), load(sys.argv[2])
# Only format / error / shape lines are deterministic across machines.
keys = ['DSP_MAIN_VALID', 'DSP_ACTIVE_RC', 'DSP_ACTIVE_COUNT_OK',
        'DSP_ACTIVE_0_RC', 'DSP_ACTIVE_0_COUNT_OK', 'DSP_BOUNDS_ORIGIN0',
        'DSP_PIXW_MATCHES_BOUNDS', 'DSP_PIXH_MATCHES_BOUNDS',
        'DSP_MODE_NONNULL', 'DSP_MODE_W0', 'DSP_MODE_H0',
        'DSP_MODE_REFRESH0', 'DSP_ISMAIN_MAIN', 'DSP_SCREENSIZE_POS']
bad = []
for k in keys:
    if k not in host:
        bad.append(f'{k}: host line missing')
    elif k not in guest:
        bad.append(f'{k}: guest line missing')
    elif guest[k].strip() != host[k].strip():
        bad.append(f'{k}: host={host[k]} guest={guest[k]}')
# The guest framebuffer is 1280x800; the host display is not.
values = {'DSP_PIXW_VALUE': '1280', 'DSP_PIXH_VALUE': '800',
          'DSP_BOUNDS_W_VALUE': '1280', 'DSP_BOUNDS_H_VALUE': '800',
          'DSP_MODE_W_VALUE': '1280', 'DSP_MODE_H_VALUE': '800'}
for k, want in values.items():
    if k not in guest:
        bad.append(f'{k}: guest line missing')
    elif guest[k].strip() != want:
        bad.append(f'{k}: guest={guest[k]} want {want} (guest framebuffer)')
if bad:
    print('X2 display FAIL:')
    for b in bad: print('  ' + b)
    sys.exit(1)
print('X2 display PASS: %d format/error lines match host, %d guest values are 1280x800'
      % (len(keys), len(values)))
PY
