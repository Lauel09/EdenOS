#!/bin/sh
# Queue-robustness gate: 10k injected events, SYN_DROPPED, close/reopen and
# two concurrent readers, all through the evdev test write hook.
set -eu

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
OUT=${1:-out/w2-stressgate}
mkdir -p "$OUT"

sh "$ROOT/tools/tests/w2-build-tools.sh"

# xnu-boot.sh does `rm -rf "$OUT"`, so the serial script must live outside it.
"$ROOT/tools/xnu-boot.sh" --boot-args -s --no-build --fast \
    --serial-input "$ROOT/tools/tests/w2-stressgate-serial.txt" \
    --stop-on 'W2STRESS-DONE' \
    --secs 240 --out "$OUT" > "$OUT-run.log" 2>&1 || true

log="$OUT/serial.log"
[ -f "$log" ] || { echo "w2-stressgate: no serial log" >&2; exit 1; }
grep -a -q 'W2STRESS-PASS' "$log" || {
    echo "w2-stressgate: stress assertions failed" >&2
    grep -a 'W2STRESS' "$log" | tail -20 >&2 || true
    exit 1
}
grep -a -q 'W2STRESS-EXIT=0' "$log" || {
    echo "w2-stressgate: guest tool exited non-zero" >&2; exit 1; }
echo "w2-stressgate: PASS (SYN_DROPPED, reopen and multi-reader all healthy)"
