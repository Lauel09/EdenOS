#!/bin/sh
# C0 (sprint 8, M5-3): one boot that instruments every stage of the Cocoa
# drawing path (NSView drawRect -> NSWindow backing store -> shm/RPC handoff
# -> WindowServer compositor -> framebuffer) and names the FIRST stage that
# does not hold the app's green pixels.
#
#   tools/tests/C0-trace.sh [N]
#   tools/tests/C0-trace.sh --analyze out/C0-trace-1   # re-read an existing boot
#
# Rebuilds only this lane's components (AppKit, CoreGraphics, WindowServer)
# with the per-component helpers, then runs the same guest workload as
# A1-gate34.sh.  Leaves out/C0-trace-N/trace.log, app.ppm and serial.log.
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
cd "$ROOT" || exit 1

analyze() {
    REL=$1
    LOG="$REL/serial.log"
    mkdir -p "$REL"
    : > "$REL/trace.log"

    echo "===== C0 stage markers (deduplicated) =====" | tee -a "$REL/trace.log"
    if [ -f "$LOG" ]; then
        tr -d '\r' < "$LOG" | grep -a 'C0TRACE-' | sort -u | tee -a "$REL/trace.log"
    else
        echo "No serial log (boot never started)" | tee -a "$REL/trace.log"
    fi

    echo "===== framebuffer assertion =====" | tee -a "$REL/trace.log"
    fb_greenish=0
    if [ -f "$REL/app.ppm" ]; then
        python3 tools/fbcheck.py "$REL/app.ppm" \
            --expect 500,340,120,120=00ff00:0.8 2>&1 | tee -a "$REL/trace.log" || true
        fb_greenish=$(/usr/bin/python3 - "$REL/app.ppm" <<'PY'
import sys
f = open(sys.argv[1], "rb"); data = f.read(); f.close()
pos = 0; tok = []
while len(tok) < 4:
    while data[pos:pos + 1].isspace(): pos += 1
    if data[pos:pos + 1] == b"#":
        while data[pos:pos + 1] != b"\n": pos += 1
        continue
    s = pos
    while not data[pos:pos + 1].isspace(): pos += 1
    tok.append(data[s:pos])
pos += 1
w, h = int(tok[1]), int(tok[2]); px = data[pos:pos + w*h*3]
x0, y0, rw, rh = 500, 340, 120, 120
n = 0
for y in range(y0, y0 + rh):
    for x in range(x0, x0 + rw):
        i = (y*w + x)*3
        r, g, b = px[i], px[i+1], px[i+2]
        if g > 200 and r < 60 and b < 60: n += 1
print(1 if n * 5 >= rw * rh else 0)
PY
        )
    else
        echo "No screendump" | tee -a "$REL/trace.log"
    fi

    draw=$(tr -d '\r' < "$LOG" 2>/dev/null | grep -c 'C0TRACE-DRAW' || true)
    backing_green=$(tr -d '\r' < "$LOG" 2>/dev/null | grep -c 'C0TRACE-BACKING-FLUSH GREEN' || true)
    rpc=$(tr -d '\r' < "$LOG" 2>/dev/null | grep -c 'C0TRACE-RPC' || true)
    ws_create=$(tr -d '\r' < "$LOG" 2>/dev/null | grep -c 'C0TRACE-WS-CREATE' || true)
    ws_green=$(tr -d '\r' < "$LOG" 2>/dev/null | grep -c 'C0TRACE-WS-COMPOSITE GREEN' || true)
    fb_exact=0
    if [ -f "$REL/app.ppm" ] && python3 tools/fbcheck.py "$REL/app.ppm" \
            --expect 500,340,120,120=00ff00:0.8 >/dev/null 2>&1; then
        fb_exact=1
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
    elif [ "$fb_greenish" -eq 0 ]; then
        stage="S5 framebuffer: compositor had green but the screendump did not (drawImage/present)"
    elif [ "$fb_exact" -eq 0 ]; then
        stage="S5 color value: framebuffer holds green but not Apple's #00ff00 (NSColor greenColor catalog mismatch)"
    else
        stage="none - green is present at every stage (M5-3 PASS)"
    fi

    echo "FIRST-STAGE-WITHOUT-GREEN: $stage" | tee -a "$REL/trace.log"
    echo "C0-trace: PASS (trace recorded in $REL/trace.log)"
}

if [ "${1:-}" = "--analyze" ]; then
    [ -n "${2:-}" ] || { echo "C0-trace --analyze needs an out dir" >&2; exit 2; }
    analyze "$2"
    exit 0
fi

N=${1:-1}
OUT=C0-trace-$N
REL=out/$OUT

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

analyze "$REL"
