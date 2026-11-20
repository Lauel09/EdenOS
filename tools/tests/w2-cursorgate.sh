#!/bin/sh
# Gate 2: QMP relative motion -> evdev -> libinput -> WS cursor.
# Two screendumps bracket the injection; w2-cursorcheck.py proves the cursor
# pixels moved by the expected delta (40 px right, 0 px vertical).
set -eu

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
OUT=${1:-out/w2-cursorgate}
mkdir -p "$OUT"

sh "$ROOT/tools/tests/w2-build-tools.sh"

sh "$ROOT/tools/tests/w2-xnu-boot.sh" \
    --boot-args -s --no-build --fast \
    --test-job "$ROOT/tools/tests/org.ravyn.w2cursor.plist" \
    --serial-input "$ROOT/tools/tests/w2-cursor-serial.txt" \
    --input-script "$ROOT/tools/tests/w2-cursor.qmp" \
    --screendump "$OUT/before.ppm@W2CUR-BEFORE-42" \
    --screendump "$OUT/after.ppm@W2CUR-AFTER-42" \
    --stop-on 'W2CUR-DONE-42' \
    --secs 700 --out "$OUT" > "$OUT-run.log" 2>&1 || true

log="$OUT/serial.log"
[ -f "$log" ] || { echo "w2-cursorgate: no serial log" >&2; exit 1; }
grep -a -q 'W2CUR-BEFORE-42' "$log" || {
    echo "w2-cursorgate: no before marker" >&2; exit 1; }
grep -a -q 'W2CUR-AFTER-42' "$log" || {
    echo "w2-cursorgate: no after marker" >&2; exit 1; }
if [ -s "$OUT/qmp-input.log" ]; then
    echo "w2-cursorgate: QMP injector failed:" >&2
    cat "$OUT/qmp-input.log" >&2
    exit 1
fi
python3 "$ROOT/tools/tests/w2-cursorcheck.py" "$OUT/before.ppm" "$OUT/after.ppm"
echo "w2-cursorgate: PASS (QMP motion moved the WS cursor)"
