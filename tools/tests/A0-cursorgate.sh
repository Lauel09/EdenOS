#!/bin/sh
# A0 item 1/2 gate: the WS cursor is a visible arrow (black core + white
# outline) on the ravyn default desktop background, and follows QMP pointer
# motion to two distinct positions.  Three screendumps bracket the moves.
set -eu

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
RT=$(CDPATH= cd -- "$ROOT/.." && pwd)
[ -d "$RT/coord" ] || RT=$(CDPATH= cd -- "$ROOT/../../.." && pwd)  # main tree, else wt/<ID>/ravynos
COORD=$RT/coord
OUT=${1:-out/A0-cursorgate}
mkdir -p "$OUT"

# Shared QEMU boot slot (COMMON.md section 2).
SLOT=0
while [ "$SLOT" -eq 0 ]; do
    for n in 1 2 3; do
        if mkdir "$COORD/bootslot.$n" 2>/dev/null; then SLOT=$n; break; fi
    done
    if [ "$SLOT" -eq 0 ]; then sleep 0.5; fi
done
echo "A0 $(date +%s)" > "$COORD/bootslot.$SLOT/owner"
cleanup() {
    rm -f "$COORD/bootslot.$SLOT/owner"
    rmdir "$COORD/bootslot.$SLOT" 2>/dev/null || true
}
trap cleanup EXIT

free_gb=$(df -g "$RT" | awk 'NR==2{print $4}')
if [ "$free_gb" -lt 20 ]; then
    rm -rf "$ROOT"/out/A0-*/root.img "$ROOT"/out/A0-*/vars.fd \
           "$ROOT"/out/A0-*/fat "$ROOT"/out/A0-*/root
fi
if [ "$free_gb" -lt 10 ]; then
    echo "A0-cursorgate: only ${free_gb}GB free, waiting" >&2
    sleep 300
fi

# Rebuild the private WindowServer from the worktree sources.
BUILD="$ROOT/../build" sh "$ROOT/tools/tests/w1-build-ws.sh" > "$OUT/ws-build.log" 2>&1 || {
    echo "A0-cursorgate: WindowServer build failed (see $OUT/ws-build.log)" >&2
    tail -20 "$OUT/ws-build.log" >&2
    exit 1
}
# launchd runs the app-bundle executable, not /usr/local/bin/WindowServer.
cp -f "$ROOT/../build/sysroot/usr/local/bin/WindowServer" \
      "$ROOT/../build/sysroot/System/Library/CoreServices/WindowServer.app/Contents/MacOS/WindowServer"

sh "$ROOT/tools/tests/w2-xnu-boot.sh" \
    --boot-args -s --no-build --fast \
    --test-job "$ROOT/tools/tests/org.ravyn.w2cursor.plist" \
    --serial-input "$ROOT/tools/tests/A0-cursor-serial.txt" \
    --input-script "$ROOT/tools/tests/A0-cursor.qmp" \
    --screendump "$OUT/p1.ppm@A0CUR-POS1-42" \
    --screendump "$OUT/p2.ppm@A0CUR-POS2-42" \
    --screendump "$OUT/p3.ppm@A0CUR-POS3-42" \
    --stop-on 'A0CUR-DONE-42' \
    --secs 700 --out "$OUT" > "$OUT-run.log" 2>&1 || true

log="$OUT/serial.log"
[ -f "$log" ] || { echo "A0-cursorgate: no serial log" >&2; exit 1; }
for m in A0WS-READY A0CUR-POS1-42 A0CUR-POS2-42 A0CUR-POS3-42; do
    grep -a -q "$m" "$log" || { echo "A0-cursorgate: marker $m missing" >&2; exit 1; }
done
if [ -s "$OUT/qmp-input.log" ]; then
    echo "A0-cursorgate: QMP injector failed:" >&2
    cat "$OUT/qmp-input.log" >&2
    exit 1
fi
CAL=
[ "${A0_CALIBRATE:-0}" = 1 ] && CAL=--calibrate
python3 "$ROOT/tools/tests/A0-cursorcheck.py" $CAL \
    "$OUT/p1.ppm" "$OUT/p2.ppm" "$OUT/p3.ppm"
echo "A0-cursorgate: PASS"
