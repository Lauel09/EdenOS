#!/bin/sh
# X2 final gates (one shared boot slot, held for the whole run):
#   * item 3 display probe (X2_NO_SLOT=1; reuses this slot)
#   * regression floor: drawshot + multi-user login
# The item 2 CGS probe runs in w4-cgs-probe.sh with its own slot.
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
cd "$ROOT" || exit 1
COORD=$ROOT/../coord
[ -d "$COORD" ] || COORD=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")/coord
slot=""
until { if mkdir "$COORD/bootslot.1" 2>/dev/null; then slot=1;
       elif mkdir "$COORD/bootslot.2" 2>/dev/null; then slot=2; fi
       [ -n "$slot" ]; } do sleep 20; done
echo X2 > "$COORD/bootslot.$slot/owner"
cleanup() { rm -f "$COORD/bootslot.$slot/owner"; rmdir "$COORD/bootslot.$slot" 2>/dev/null || true; }
trap cleanup EXIT INT TERM
echo "X2 final gates: holding boot slot $slot"

FAIL=0
gate() {
    label=$1; shift
    echo "x2-final: START $label"
    if "$@"; then echo "x2-final: PASS $label"; else echo "x2-final: FAIL $label"; FAIL=1; fi
}

X2_NO_SLOT=1; export X2_NO_SLOT
W4_NO_SLOT=1; export W4_NO_SLOT
gate cgs-probe sh tools/tests/w4-cgs-probe.sh out/X2-probe
gate display-probe sh tools/tests/X2-display-probe.sh
unset X2_NO_SLOT W4_NO_SLOT
gate drawshot sh tools/tests/drawshot.sh out/X2-drawshot
gate multiuser-login sh tools/xnu-boot.sh \
    --serial-expect 'login: ' \
    --serial-input tools/tests/mu-login-serial.txt \
    --stop-on 'MU-LOGIN-OK' \
    --secs 600 --out out/X2-mulogin

for d in out/X2-probe out/X2-display out/X2-drawshot out/X2-mulogin; do
    rm -rf "$d/root.img" "$d/vars.fd" "$d/fat" "$d/root" 2>/dev/null || true
done
echo "x2-final: out dirs: out/X2-display out/X2-drawshot out/X2-mulogin"
[ "$FAIL" -eq 0 ] || { echo "x2-final: FAILED"; exit 1; }
echo "x2-final: ALL X2 FINAL GATES PASSED"
