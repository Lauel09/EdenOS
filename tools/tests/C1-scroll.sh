#!/bin/sh
# C1 item 3 gate: first-responder scrollWheel.
# A probe whose OWN view implements scrollWheel: and is the window's first
# responder must log the QMP wheel events with the host-matching deltaY sign
# (host probe: sprint-6 A2 -> wheel-up +deltaY, wheel-down -deltaY).
#
# Usage: sh tools/tests/C1-scroll.sh [out/C1-scroll-1]
# Takes/releases a shared bootslot; run in the FOREGROUND.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
OUT=${1:-out/C1-scroll-1}
NAME=$(basename "$OUT")
mkdir -p "$OUT"
fail() { echo "C1-scroll: FAIL: $*" >&2; exit 1; }

sh "$ROOT/tools/tests/w1-build-appkit.sh" > "$OUT/appkit-build.log" 2>&1 || \
    fail "AppKit build failed (see $OUT/appkit-build.log)"
sh "$ROOT/tools/tests/w1-build-ws.sh" > "$OUT/ws-build.log" 2>&1 || \
    fail "WindowServer build failed (see $OUT/ws-build.log)"
cp -f "$ROOT/../build/sysroot/usr/local/bin/WindowServer" \
      "$ROOT/../build/sysroot/System/Library/CoreServices/WindowServer.app/Contents/MacOS/WindowServer"
sh "$ROOT/tools/tests/C1-build-scrollprobe.sh" > "$OUT/probe-build.log" 2>&1 || \
    fail "probe build failed (see $OUT/probe-build.log)"

MAIN=/Users/ariya/Documents/ravyn-os-test/ravynos
mkdir -p "$ROOT/tools/bootloader"
[ -f "$ROOT/tools/bootloader/BOOTX64.EFI" ] || \
    cp -f "$MAIN/tools/bootloader/BOOTX64.EFI" "$ROOT/tools/bootloader/BOOTX64.EFI"

BOOT_SCRIPT=tools/tests/C1-xnu-boot.sh \
sh "$ROOT/tools/tests/C1-runboot.sh" "$NAME" \
    --boot-args -s --no-build --fast \
    --test-job "$ROOT/tools/tests/org.ravyn.w2cursor.plist" \
    --serial-input "$ROOT/tools/tests/C1-scroll-serial.txt" \
    --input-script "$ROOT/tools/tests/C1-scroll.qmp" \
    --stop-on "C1SCROLL-STOP-$((6*7))" \
    --secs "${C1_SECS:-700}" --out "$OUT" > "$OUT-run.log" 2>&1 || true

log="$OUT/serial.log"
[ -f "$log" ] || fail "no serial log"
grep -a -q 'C1SCROLL-READY' "$log" || fail "probe never became ready"
grep -a -q 'C1SCROLL-FIRST=YES' "$log" || \
    fail "probe view was not made first responder"
if [ -s "$OUT/qmp-input.log" ]; then
    echo "C1-scroll: QMP injector failed:" >&2; cat "$OUT/qmp-input.log" >&2
    fail "QMP wheel injection failed"
fi
echo "---- view's own scrollWheel lines ----"
grep -a '^C1SCROLL view scrollWheel' "$log" | head -20 || true

python3 - "$log" <<'PY'
import re, sys
raw = open(sys.argv[1], "rb").read().decode("utf-8", "replace")
rows = re.findall(r"C1SCROLL view scrollWheel deltaY=([+-]?[\d.]+) "
                  r"deltaX=([+-]?[\d.]+) precise=(\d+) phase=(\d+) "
                  r"sdY=([+-]?[\d.]+) sdX=([+-]?[\d.]+) type=(\d+)", raw)
if not rows:
    sys.exit("C1-scroll: FAIL: the view's own scrollWheel: was never called")
ups = [r for r in rows if float(r[0]) > 0]
downs = [r for r in rows if float(r[0]) < 0]
# Host probe (sprint-6 A2): wheel-up -> +deltaY, wheel-down -> -deltaY.
if not ups:
    sys.exit("C1-scroll: FAIL: no wheel-up +deltaY (host sign is +)")
if not downs:
    sys.exit("C1-scroll: FAIL: no wheel-down -deltaY (host sign is -)")
for r in rows:
    dy, dx, precise, phase, sdy, sdx, typ = r
    if precise != "0" or phase != "0" or typ != "22":
        sys.exit("C1-scroll: FAIL: scroll API values %s/%s/%s want 0/0/22" %
                 (precise, phase, typ))
    if abs(float(sdy) - float(dy)) > 0.05 or abs(float(sdx) - float(dx)) > 0.05:
        sys.exit("C1-scroll: FAIL: scrollingDelta %s/%s != delta %s/%s" %
                 (sdy, sdx, dy, dx))
print("C1-scroll: PASS first responder's own scrollWheel: got up +%s "
      "and down %s; host sign matches" % (ups[0][0], downs[0][0]))
PY
echo "C1-scroll: PASS (out=$OUT)"
