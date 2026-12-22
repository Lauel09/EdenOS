#!/bin/sh
# W1 gate 2: three screendumps prove z-order, recompositing and damage.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
OUT=${1:-out/W1-stack-1}
log="$OUT/serial.log"
[ -f "$log" ] || { echo "w1-check-stack: no serial log" >&2; exit 1; }
# The boot is stopped on W1S-DONE before the apps' long run loops print
# their final DONE; liveness up to the move is proven by the three dumps.
for m in W1S1-READY W1S1-FRONT W1S2-READY W1S2-MOVED; do
    grep -a -q "$m" "$log" || { echo "w1-check-stack: missing $m" >&2; exit 1; }
done
if grep -a -q -E 'signal 10|SIGBUS|signal 11|crashed:' "$log"; then
    echo "w1-check-stack: a crash occurred" >&2; exit 1
fi
echo "w1-check-stack: both apps alive through the reorder"
# Overlap region (top-left origin): x 550-650, y 350-450.
# New blue location after move: x 900-980, y 360-440.
python3 "$ROOT/tools/fbcheck.py" "$OUT/dump1.ppm" --expect 550,360,100,80=0000ff:0.8 || {
    echo "w1-check-stack: dump1 overlap not blue" >&2; exit 1; }
python3 "$ROOT/tools/fbcheck.py" "$OUT/dump2.ppm" --expect 550,360,100,80=00ff00:0.8 || {
    echo "w1-check-stack: dump2 overlap not green after orderFront" >&2; exit 1; }
python3 "$ROOT/tools/fbcheck.py" "$OUT/dump3.ppm" \
    --expect 550,360,100,80=00ff00:0.8 --expect 900,360,80,80=0000ff:0.8 || {
    echo "w1-check-stack: dump3 exposed/moved regions wrong" >&2; exit 1; }
echo "w1-check-stack: PASS"
