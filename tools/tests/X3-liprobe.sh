#!/bin/sh
# X3 diagnostic: boot -s and run the libinput debug probe on the guest console.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
OUT=${1:-out/X3-liprobe}
mkdir -p "$OUT"

sh "$ROOT/tools/tests/X3-build-libinputprobe.sh"

sh "$ROOT/tools/tests/w2-xnu-boot.sh" \
    --boot-args -s --no-build --fast \
    --serial-input "$ROOT/tools/tests/X3-liprobe-serial.txt" \
    --stop-on 'X3LI-SHELL-DONE-42' \
    --secs 700 --out "$OUT" > "$OUT-run.log" 2>&1 || true

log="$OUT/serial.log"
[ -f "$log" ] || { echo "X3-liprobe: no serial log" >&2; exit 1; }
grep -a -q 'X3LI-READY' "$log" || { echo "X3-liprobe: probe never ready" >&2; exit 1; }
grep -a -q 'X3LI-DONE' "$log" || { echo "X3-liprobe: probe did not finish" >&2; exit 1; }
echo "X3-liprobe: probe output captured in $log"
grep -a '^X3LI' "$log" | head -80
