#!/bin/sh
# C1 item 2 gate: cursor over an app window.
# Runs the A1-Demo windowed app, moves the WS arrow across the window's right
# edge with QMP, and checks the screendumps for a visible arrow over window
# pixels and no leftover arrow pixels at its previous position (B2 next step 2).
# This is a gate script only: a failure is reported as a cross-lane request to
# C0 (AppKit/SkyLight compositing), not fixed here.
#
# Usage: sh tools/tests/C1-cursorwin.sh [out/C1-cursorwin-1]
# Takes/releases a shared bootslot; run in the FOREGROUND.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
OUT=${1:-out/C1-cursorwin-1}
NAME=$(basename "$OUT")
mkdir -p "$OUT"
fail() { echo "C1-cursorwin: FAIL: $*" >&2; exit 1; }

# Rebuild the private WindowServer and the windowed app.
BUILD="$ROOT/../build" sh "$ROOT/tools/tests/w1-build-ws.sh" > "$OUT/ws-build.log" 2>&1 || \
    fail "WindowServer build failed (see $OUT/ws-build.log)"
cp -f "$ROOT/../build/sysroot/usr/local/bin/WindowServer" \
      "$ROOT/../build/sysroot/System/Library/CoreServices/WindowServer.app/Contents/MacOS/WindowServer"
sh "$ROOT/tools/tests/A1-build-demo.sh" > "$OUT/demo-build.log" 2>&1 || \
    fail "A1-Demo build failed (see $OUT/demo-build.log)"

MAIN=/Users/ariya/Documents/ravyn-os-test/ravynos
mkdir -p "$ROOT/tools/bootloader"
[ -f "$ROOT/tools/bootloader/BOOTX64.EFI" ] || \
    cp -f "$MAIN/tools/bootloader/BOOTX64.EFI" "$ROOT/tools/bootloader/BOOTX64.EFI"

BOOT_SCRIPT=tools/tests/C1-xnu-boot.sh \
sh "$ROOT/tools/tests/C1-runboot.sh" "$NAME" \
    --boot-args -s --no-build --fast \
    --test-job "$ROOT/tools/tests/org.ravyn.w2cursor.plist" \
    --serial-input "$ROOT/tools/tests/C1-cursorwin-serial.txt" \
    --input-script "$ROOT/tools/tests/C1-cursorwin.qmp" \
    --screendump "$OUT/p-out1.ppm@C1CW-POS1-42" \
    --screendump "$OUT/p-in.ppm@C1CW-POS2-42" \
    --screendump "$OUT/p-out2.ppm@C1CW-POS3-42" \
    --stop-on "C1CW-DONE-$((6*7))" \
    --secs "${C1_SECS:-700}" --out "$OUT" > "$OUT-run.log" 2>&1 || true

log="$OUT/serial.log"
[ -f "$log" ] || fail "no serial log"
for m in A0WS-READY C1CW-PID C1CW-POS1-42 C1CW-POS2-42 C1CW-POS3-42; do
    grep -a -q "$m" "$log" || fail "marker $m missing from serial log"
done
if [ -s "$OUT/qmp-input.log" ]; then
    echo "C1-cursorwin: QMP injector failed:" >&2; cat "$OUT/qmp-input.log" >&2
    fail "QMP pointer motion failed"
fi
python3 "$ROOT/tools/tests/C1-cursorwincheck.py" \
    "$OUT/p-out1.ppm" "$OUT/p-in.ppm" "$OUT/p-out2.ppm" || {
        echo "C1-cursorwin: FAIL -> cross-lane request to C0 (AppKit/SkyLight " \
             "compositing); out=$OUT" >&2
        exit 1
    }
echo "C1-cursorwin: PASS cursor crossed the window edge with no trail (out=$OUT)"
