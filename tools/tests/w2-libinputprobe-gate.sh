#!/bin/sh
# Diagnostic: does libinput see the evdev nodes and QMP motion?
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
OUT=${1:-out/w2-libinputprobe}
mkdir -p "$OUT"

sh "$ROOT/tools/tests/w2-build-libinputprobe.sh"

sh "$ROOT/tools/tests/w2-xnu-boot.sh" \
    --boot-args -s --no-build --fast \
    --serial-input "$ROOT/tools/tests/w2-libinputprobe-serial.txt" \
    --input-script "$ROOT/tools/tests/w2-libinputprobe.qmp" \
    --stop-on 'W2LI-DONE' \
    --secs 600 --out "$OUT" > "$OUT-run.log" 2>&1 || true

log="$OUT/serial.log"
[ -f "$log" ] || { echo "no serial log" >&2; exit 1; }
grep -a 'W2LI' "$log" | LC_ALL=C tr -cd '\11\12\15\40-\176'
