#!/bin/sh
# Real-input gate: drive QEMU's PS/2 keyboard/mouse via QMP input-send-event
# and prove the kernel's polled i8042 -> evdev path delivers the expected
# events to the guest.  No compositor required.
#
# The upstream --input-script path is not in the committed xnu-boot.sh (it is
# an uncommitted W3-lane change).  tools/tests/w2-xnu-boot.sh is a vendored
# copy with only that 25-line delta, so this gate is self-contained on W2's
# branch.  Cross-lane request: land the delta in tools/xnu-boot.sh and drop
# the shim.
set -eu

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
OUT=${1:-out/w2-inputgate}
mkdir -p "$OUT"

sh "$ROOT/tools/tests/w2-build-tools.sh"

"$ROOT/tools/tests/w2-xnu-boot.sh" --boot-args -s --no-build --fast \
    --serial-input "$ROOT/tools/tests/w2-evdev-qmp-serial.txt" \
    --input-script "$ROOT/tools/tests/w2-inputgate.qmp" \
    --stop-on 'W2QMP-DONE' \
    --secs 600 --out "$OUT" > "$OUT-run.log" 2>&1 || true

log="$OUT/serial.log"
[ -f "$log" ] || { echo "w2-inputgate: no serial log" >&2; exit 1; }
grep -a -q 'W2QMP-READY' "$log" || {
    echo "w2-inputgate: guest capture tool never became ready" >&2; exit 1; }
grep -a -q 'W2QMP-DONE' "$log" || {
    echo "w2-inputgate: guest capture never completed" >&2; exit 1; }

fail=0
check() { grep -a -q "$1" "$log" || { echo "w2-inputgate: missing $2" >&2; fail=1; }; }
# Keyboard: EV_KEY=1: KEY_A 0x1e, LEFTSHIFT 0x2a, RET 0x1c; down=1.
# Mouse: EV_REL=2 (REL_X=0, REL_Y=1), BTN_LEFT=0x110.
check 'W2QMP EV 0 1 30 1' 'KEY_A down'
check 'W2QMP EV 0 1 42 1' 'LEFTSHIFT down'
check 'W2QMP EV 0 1 28 1' 'RET down'
check 'W2QMP EV 1 2 0 10'  'REL_X +10'
check 'W2QMP EV 1 2 1 -5'  'REL_Y -5'
check 'W2QMP EV 1 1 272 1' 'BTN_LEFT down'
grep -a -q 'i8042 keyboard/mouse polling enabled' "$log" || {
    echo "w2-inputgate: polled i8042 did not initialise" >&2; fail=1; }
[ "$fail" -eq 0 ] || exit 1
echo "w2-inputgate: PASS (real QEMU PS/2 keys + motion + click reached evdev)"
