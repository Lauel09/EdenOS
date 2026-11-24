#!/bin/sh
# C0 (sprint 8, M5-3): one boot that instruments every stage of the Cocoa
# drawing path (NSView drawRect -> NSWindow backing store -> shm/RPC handoff
# -> WindowServer compositor -> framebuffer) and names the FIRST stage that
# does not hold the app's green pixels.
#
#   tools/tests/C0-trace.sh [N]
#
# Rebuilds only this lane's components (AppKit, CoreGraphics, WindowServer)
# with the per-component helpers, then runs the same guest workload as
# A1-gate34.sh.  Leaves out/C0-trace-N/trace.log, app.ppm and serial.log.
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
N=${1:-1}
OUT=C0-trace-$N
REL=out/$OUT
cd "$ROOT" || exit 1

echo "C0-trace: rebuild AppKit, CoreGraphics and WindowServer (private build dir)"
sh tools/tests/A1-build-cocoa.sh > "$REL-build.log" 2>&1 || {
    tail -40 "$REL-build.log" >&2; exit 1; }
sh tools/tests/w4-build-skylight.sh >> "$REL-build.log" 2>&1 || {
    tail -40 "$REL-build.log" >&2; exit 1; }
sh tools/tests/w1-build-ws.sh >> "$REL-build.log" 2>&1 || {
    tail -40 "$REL-build.log" >&2; exit 1; }

echo "C0-trace: boot the unmodified host Cocoa app (slot via A1-runboot.sh)"
XNU_BOOT_FAST=1 sh tools/tests/A1-runboot.sh "$OUT" \
    --boot-args -s \
    --serial-input "$ROOT/tools/tests/A1-combo-serial.txt" \
    --test-job "$ROOT/tools/tests/org.ravyn.d16ws.plist" \
    --stop-on 'Y9APP-ALL-DONE-45' \
    --screendump "$REL/app.ppm@Y9APP-WINDOW-OK" \
    --secs "${C0_SECS:-600}" --out "$REL" > "$REL-run.log" 2>&1 || true

mkdir -p "$REL"
LOG="$REL/serial.log"
: > "$REL/trace.log"

echo "===== C0 stage markers (deduplicated) =====" | tee -a "$REL/trace.log"
if [ -f "$LOG" ]; then
    tr -d '\r' < "$LOG" | grep -a 'C0TRACE-' | sort -u | tee -a "$REL/trace.log"
else
    echo "No serial log (boot never started)" | tee -a "$REL/trace.log"
fi

echo "===== framebuffer assertion =====" | tee -a "$REL/trace.log"
if [ -f "$REL/app.ppm" ]; then
    python3 tools/fbcheck.py "$REL/app.ppm" --expect 500,340,120,120=00ff00:0.8 \
        2>&1 | tee -a "$REL/trace.log" || true
else
    echo "No screendump" | tee -a "$REL/trace.log"
fi

# Name the first stage without green.  Each stage's marker only appears when
# that stage was reached; the GREEN variants only appear when the pixel was
# actually present at that stage.
draw=$(tr -d '\r' < "$LOG" 2>/dev/null | grep -c 'C0TRACE-DRAW' || true)
backing_green=$(tr -d '\r' < "$LOG" 2>/dev/null | grep -c 'C0TRACE-BACKING-FLUSH GREEN' || true)
rpc=$(tr -d '\r' < "$LOG" 2>/dev/null | grep -c 'C0TRACE-RPC' || true)
ws_create=$(tr -d '\r' < "$LOG" 2>/dev/null | grep -c 'C0TRACE-WS-CREATE' || true)
ws_green=$(tr -d '\r' < "$LOG" 2>/dev/null | grep -c 'C0TRACE-WS-COMPOSITE GREEN' || true)
fb_green=0
if [ -f "$REL/app.ppm" ] && python3 tools/fbcheck.py "$REL/app.ppm" \
        --expect 500,340,120,120=00ff00:0.8 >/dev/null 2>&1; then
    fb_green=1
fi

stage="unknown (no C0TRACE markers; boot did not reach the drawing path)"
if [ "$draw" -eq 0 ]; then
    stage="S1 drawRect: not invoked (NSView display cycle never reached the colored view)"
elif [ "$backing_green" -eq 0 ]; then
    stage="S2 NSWindow backing store: no green pixel after drawRect (color/fill or shm write)"
elif [ "$rpc" -eq 0 ] || [ "$ws_create" -eq 0 ]; then
    stage="S3 shm/RPC handoff: client or server window surface was not created"
elif [ "$ws_green" -eq 0 ]; then
    stage="S4 WindowServer compositor: shared surface has no green (shm path/geometry mismatch)"
elif [ "$fb_green" -eq 0 ]; then
    stage="S5 framebuffer: compositor had green but the screendump did not (drawImage/present)"
else
    stage="none - green is present at every stage (M5-3 PASS)"
fi

echo "FIRST-STAGE-WITHOUT-GREEN: $stage" | tee -a "$REL/trace.log"
echo "C0-trace: PASS (trace recorded in $REL/trace.log)"
exit 0
