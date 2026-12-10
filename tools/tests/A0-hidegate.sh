#!/bin/sh
# A0 item 4 gate: CGDisplayHideCursor / CGWarpMouseCursorPosition /
# CGDisplayShowCursor must reach WindowServer and change the visible cursor.
set -eu

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
RT=$(CDPATH= cd -- "$ROOT/.." && pwd)
[ -d "$RT/coord" ] || RT=$(CDPATH= cd -- "$ROOT/../../.." && pwd)  # main tree, else wt/<ID>/ravynos
COORD=$RT/coord
OUT=${1:-out/A0-hidegate}
mkdir -p "$OUT"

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

BUILD="$ROOT/../build" sh "$ROOT/tools/tests/w1-build-ws.sh" > "$OUT/ws-build.log" 2>&1
cp -f "$ROOT/../build/sysroot/usr/local/bin/WindowServer" \
      "$ROOT/../build/sysroot/System/Library/CoreServices/WindowServer.app/Contents/MacOS/WindowServer"
BUILD="$ROOT/../build" sh "$ROOT/tools/tests/A0-build-cursorprobe.sh" \
    > "$OUT/probe-build.log" 2>&1

sh "$ROOT/tools/tests/w2-xnu-boot.sh" \
    --boot-args -s --no-build --fast \
    --test-job "$ROOT/tools/tests/org.ravyn.w2cursor.plist" \
    --serial-input "$ROOT/tools/tests/A0-hideserial.txt" \
    --screendump "$OUT/hidden.ppm@A0P-HIDDEN" \
    --screendump "$OUT/warped.ppm@A0P-WARPED" \
    --screendump "$OUT/shown.ppm@A0P-SHOWN" \
    --stop-on 'A0P-EXIT-42' \
    --secs 700 --out "$OUT" > "$OUT-run.log" 2>&1 || true

log="$OUT/serial.log"
[ -f "$log" ] || { echo "A0-hidegate: no serial log" >&2; exit 1; }
for m in 'A0WS-READY' 'A0P-HIDE-RET=0' 'A0P-WARP-RET=0' 'A0P-SHOW-RET=0' \
         'A0P-HIDDEN' 'A0P-WARPED' 'A0P-SHOWN'; do
    grep -a -q "$m" "$log" || { echo "A0-hidegate: marker $m missing" >&2; exit 1; }
done
python3 "$ROOT/tools/tests/A0-cursorhide-check.py" \
    "$OUT/hidden.ppm" "$OUT/shown.ppm"
echo "A0-hidegate: PASS"
