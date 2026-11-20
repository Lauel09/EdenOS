#!/bin/sh
# Prove the /dev/input/event0 queue end to end in the guest: the write hook,
# select() readiness and the 24-byte read() ABI.  No compositor required.
#
# The stop marker is emitted by the guest tool itself (never by the echoed
# shell command), so it is safe to leave it unanchored: under heavy host load
# the serial echo and tool output can interleave and break '^MARKER' matches.
set -eu

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
OUT=${1:-out/evdevtest}
mkdir -p "$OUT"

"$ROOT/tools/xnu-boot.sh" --boot-args -s --no-build --fast \
    --serial-input "$ROOT/tools/tests/evdevtest-serial.txt" \
    --stop-on 'EVDEVTEST-PASS' \
    --secs 240 --out "$OUT" > "$OUT-run.log" 2>&1 || true

log="$OUT/serial.log"
[ -f "$log" ] || { echo "evdevtest: no serial log" >&2; exit 1; }
grep -a -q 'EVDEVTEST OK' "$log" || {
    echo "evdevtest: no OK marker (queue/read failed)" >&2
    grep -a 'EVDEVTEST' "$log" | tail -10 >&2 || true
    exit 1
}
grep -a -q 'EVDEVTEST-EXIT=0' "$log" || {
    echo "evdevtest: guest tool exited non-zero" >&2
    exit 1
}
echo "evdevtest: PASS (guest /dev/input/event0 queue readable)"
