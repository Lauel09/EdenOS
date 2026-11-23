#!/bin/sh
# B2 item 1 gate: AppKit-level scroll wheel.  Build AppKit + WS + the scroll
# probe, boot, inject QMP wheel events, and check the view logged scrollWheel
# with the host-matching deltaY sign (wheel-up -> +, wheel-down -> -) plus the
# SDK 10.7 scroll API values (hasPreciseScrollingDeltas=NO, phase=None).
# Usage: sh tools/tests/B2-scroll.sh [out/B2-scroll-1]
# Takes/releases a shared bootslot; run in the FOREGROUND.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
COORD=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")/coord
OUT=${1:-out/B2-scroll-1}
mkdir -p "$OUT"

SLOT=
release() {
    if [ -n "$SLOT" ]; then
        rm -f "$COORD/$SLOT/owner" 2>/dev/null || true
        rmdir "$COORD/$SLOT" 2>/dev/null || true
        SLOT=
    fi
}
trap release EXIT HUP INT TERM
while [ -z "$SLOT" ]; do
    for n in 1 2 3; do
        if mkdir "$COORD/bootslot.$n" 2>/dev/null; then SLOT="bootslot.$n"; break; fi
    done
    [ -n "$SLOT" ] || sleep 20
done
printf 'B2 %s %s scroll\n' "$$" "$(date +%s)" > "$COORD/$SLOT/owner"
echo "B2-scroll: took $SLOT"

sh "$ROOT/tools/tests/B2-build-appkit.sh"
sh "$ROOT/tools/tests/w1-build-ws.sh"
sh "$ROOT/tools/tests/B2-build-scrollapp.sh"
BUILD=$ROOT/../build
cp -f "$BUILD/sysroot/usr/local/bin/WindowServer" \
      "$BUILD/sysroot/System/Library/CoreServices/WindowServer.app/Contents/MacOS/WindowServer"

# BOOTX64.EFI is an untracked build artifact; a fresh worktree lacks it.
MAIN=/Users/ariya/Documents/ravyn-os-test/ravynos
mkdir -p "$ROOT/tools/bootloader"
[ -f "$ROOT/tools/bootloader/BOOTX64.EFI" ] || \
    cp -f "$MAIN/tools/bootloader/BOOTX64.EFI" "$ROOT/tools/bootloader/BOOTX64.EFI"

M1=B2SCROLL; M2=STOP
export QMP_INPUT_TIMELINE="$OUT/qmp-timeline.txt"
sh "$ROOT/tools/tests/w2-xnu-boot.sh" \
    --boot-args -s --no-build --fast \
    --test-job "$ROOT/tools/tests/org.ravyn.w2cursor.plist" \
    --serial-input "$ROOT/tools/tests/B2-scroll-serial.txt" \
    --input-script "$ROOT/tools/tests/B2-scroll.qmp" \
    --stop-on "$M1-$M2-$((6*7))" \
    --secs 700 --out "$OUT" > "$OUT-run.log" 2>&1 || true

log="$OUT/serial.log"
[ -f "$log" ] || { echo "B2-scroll: FAIL no serial log" >&2; exit 1; }
grep -a -q 'B2SCROLL-READY' "$log" || {
    echo "B2-scroll: FAIL scroll app never became ready" >&2; exit 1; }
if [ -s "$OUT/qmp-input.log" ]; then
    echo "B2-scroll: FAIL QMP injector:" >&2; cat "$OUT/qmp-input.log" >&2; exit 1
fi
echo "---- app scrollWheel lines ----"
grep -a '^scrollWheel ' "$log" | head -20 || true
echo "---- WS input markers ----"
grep -a -E 'A2 SCROLL|Unhandled input event type 22' "$log" | head -10 || true

python3 - "$log" <<'PY'
import re, sys
raw = open(sys.argv[1], "rb").read().decode("utf-8", "replace")
rows = re.findall(r"(?m)^scrollWheel deltaY=([+-]?[\d.]+) deltaX=([+-]?[\d.]+) "
                  r"precise=(\d+) phase=(\d+) sdY=([+-]?[\d.]+) sdX=([+-]?[\d.]+) type=(\d+)", raw)
if not rows:
    sys.exit("B2-scroll: FAIL view never received scrollWheel (NSApplication case "
             "or sendEvent routing broken)")
ups = [r for r in rows if float(r[0]) > 0]
downs = [r for r in rows if float(r[0]) < 0]
if not ups:
    sys.exit("B2-scroll: FAIL no wheel-up (+deltaY) scrollWheel; host sign is +")
if not downs:
    sys.exit("B2-scroll: FAIL no wheel-down (-deltaY) scrollWheel; host sign is -")
for r in rows:
    dy, dx, precise, phase, sdy, sdx, typ = r
    if precise != "0":
        sys.exit("B2-scroll: FAIL hasPreciseScrollingDeltas=%s want 0 (wheel)" % precise)
    if phase != "0":
        sys.exit("B2-scroll: FAIL phase=%s want NSEventPhaseNone(0)" % phase)
    if typ != "22":
        sys.exit("B2-scroll: FAIL NSEvent type=%s want 22" % typ)
    if abs(float(sdy) - float(dy)) > 0.05 or abs(float(sdx) - float(dx)) > 0.05:
        sys.exit("B2-scroll: FAIL scrollingDeltaY/X %s/%s != deltaY/X %s/%s" %
                 (sdy, sdx, dy, dx))
print("B2-scroll: PASS wheel-up +deltaY=%s, wheel-down -deltaY=%s; "
      "precise=0 phase=0 type=22 sd==delta; host sign matches (A2 host probe)" %
      (ups[0][0], downs[0][0]))
PY
echo "B2-scroll: PASS (out=$OUT)"
