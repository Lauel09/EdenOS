#!/bin/sh
# D14/D16 pixel-draw proof: boot -s, run d14drawtest, screendump the guest's
# framebuffer at its FB-OK marker, and assert known pixels with fbcheck.
# Exits 0 only when the process exits cleanly AND the guest display really
# shows the CoreGraphics scene (red rect + blue background).
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
cd "$ROOT" || exit 1
OUT=${1:-out/drawshot}

tools/xnu-boot.sh --boot-args -s \
    --serial-input tools/tests/drawshot-serial.txt \
    --stop-on '^DRAW-EXIT' \
    --screendump "$OUT/draw.ppm@D14-DRAW-FB-OK" \
    --secs 240 --out "$OUT" > "$OUT-run.log" 2>&1 || {
        echo "drawshot: boot failed (see $OUT-run.log)" >&2; exit 1; }
grep -a -q '^DRAW-EXIT=0' "$OUT/serial.log" || {
    echo "drawshot: d14drawtest did not exit 0" >&2; exit 1; }
python3 tools/fbcheck.py "$OUT/draw.ppm" \
    --expect 80,620,96,96=ff0000:0.95 \
    --expect 1100,100,100,100=0000ff:0.95 || {
    echo "drawshot: screendump pixel assertion failed" >&2; exit 1; }
echo "drawshot: PASS (CoreGraphics pixels visible in guest framebuffer)"
