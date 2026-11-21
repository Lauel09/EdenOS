#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
OUT=${1:-out/X3-ioctlprobe}
mkdir -p "$OUT"
sh "$ROOT/tools/tests/X3-build-ioctlprobe.sh"
sh "$ROOT/tools/tests/w2-xnu-boot.sh" \
    --boot-args -s --no-build --fast \
    --serial-input "$ROOT/tools/tests/X3-ioctlprobe-serial.txt" \
    --stop-on 'X3IO-SHELL-DONE-42' \
    --secs 700 --out "$OUT" > "$OUT-run.log" 2>&1 || true
log="$OUT/serial.log"
[ -f "$log" ] || { echo "X3-ioctlprobe: no serial log" >&2; exit 1; }
grep -a '^X3IO' "$log" | head -60
grep -a -q 'X3IO-SHELL-DONE-42' "$log" || { echo "X3-ioctlprobe: probe did not finish" >&2; exit 1; }
