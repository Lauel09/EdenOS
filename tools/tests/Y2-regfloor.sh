#!/bin/sh
# Y2 regression floor: one shared boot slot for all three gates.
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
cd "$ROOT" || exit 1
COORD=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")/coord
slot=""
until { if mkdir "$COORD/bootslot.1" 2>/dev/null; then slot=1;
       elif mkdir "$COORD/bootslot.2" 2>/dev/null; then slot=2;
       elif mkdir "$COORD/bootslot.3" 2>/dev/null; then slot=3; fi
       [ -n "$slot" ]; } do sleep 20; done
echo Y2 > "$COORD/bootslot.$slot/owner"
cleanup() { rm -f "$COORD/bootslot.$slot/owner"; rmdir "$COORD/bootslot.$slot" 2>/dev/null || true; }
trap cleanup EXIT INT TERM
echo "Y2 regfloor: holding boot slot $slot"

FAIL=0
gate() {
    label=$1; shift
    echo "y2-regfloor: START $label"
    if "$@"; then echo "y2-regfloor: PASS $label"; else echo "y2-regfloor: FAIL $label"; FAIL=1; fi
}
gate drawshot sh tools/tests/drawshot.sh out/Y2-drawshot
gate wsdrawshot sh tools/tests/wsdrawshot.sh out/Y2-wsdrawshot
gate multiuser-login sh -c 'sh tools/xnu-boot.sh \
    --serial-expect "login: " \
    --serial-input tools/tests/mu-login-serial.txt \
    --stop-on "MU-LOGIN-OK" \
    --secs 600 --out out/Y2-mulogin > out/Y2-mulogin-run.log 2>&1; \
    grep -a -q "MU-LOGIN-OK" out/Y2-mulogin/serial.log'

for d in out/Y2-drawshot out/Y2-wsdrawshot out/Y2-mulogin; do
    rm -rf "$d/root.img" "$d/vars.fd" "$d/fat" "$d/root" 2>/dev/null || true
done
echo "y2-regfloor: out dirs: out/Y2-drawshot out/Y2-wsdrawshot out/Y2-mulogin"
[ "$FAIL" -eq 0 ] || { echo "y2-regfloor: FAILED"; exit 1; }
echo "y2-regfloor: ALL PASSED"
