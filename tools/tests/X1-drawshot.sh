#!/bin/sh
# X1 regression floor: same gate as drawshot.sh (CoreGraphics pixels visible
# in the guest framebuffer) but with --secs 600 for the loaded sprint-3 machine
# and a tty-echo-tolerant DRAW-EXIT=0 check.  No shared files are edited.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
OUT=${1:-out/X1-drawshot}
cd "$ROOT" || exit 1

tools/xnu-boot.sh --boot-args -s \
    --serial-input tools/tests/drawshot-serial.txt \
    --stop-on '^DRAW-EXIT' \
    --screendump "$OUT/draw.ppm@D14-DRAW-FB-OK" \
    --secs 600 --out "$OUT" > "$OUT-run.log" 2>&1 || {
        echo "X1-drawshot: boot failed (see $OUT-run.log)" >&2; exit 1; }
grep -a -q 'DRAW-EXIT=0' "$OUT/serial.log" || {
    echo "X1-drawshot: d14drawtest did not exit 0" >&2; exit 1; }
python3 tools/fbcheck.py "$OUT/draw.ppm" \
    --expect 80,620,96,96=ff0000:0.95 \
    --expect 1100,100,100,100=0000ff:0.95 || {
    echo "X1-drawshot: screendump pixel assertion failed" >&2; exit 1; }
echo "X1-drawshot: PASS (CoreGraphics pixels visible in guest framebuffer)"
