#!/bin/sh
# Y6 COMMON.md section 4 regression floor, each boot under a shared bootslot:
# drawshot (CoreGraphics pixels), wsdrawshot (WindowServer compositor), and a
# multi-user login boot (--serial-expect 'login: ' + mu-login-serial.txt).
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
COORD=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")/coord
cd "$ROOT" || exit 1

SLOT=
release() {
    if [ -n "$SLOT" ]; then
        rm -f "$COORD/$SLOT/owner" 2>/dev/null || true
        rmdir "$COORD/$SLOT" 2>/dev/null || true
        SLOT=
    fi
}
trap release EXIT HUP INT TERM
take_slot() {
    while :; do
        if mkdir "$COORD/bootslot.1" 2>/dev/null; then SLOT=bootslot.1; break; fi
        if mkdir "$COORD/bootslot.2" 2>/dev/null; then SLOT=bootslot.2; break; fi
        if mkdir "$COORD/bootslot.3" 2>/dev/null; then SLOT=bootslot.3; break; fi
        sleep 20
    done
    echo "Y6 $(date +%s) regfloor" > "$COORD/$SLOT/owner"
    echo "Y6-regfloor: took $SLOT"
}

FAIL=0
take_slot
if sh tools/tests/drawshot.sh out/Y6-reg-drawshot > out/Y6-reg-drawshot-run.log 2>&1; then
    echo "Y6-regfloor: drawshot PASS (out/Y6-reg-drawshot)"
else
    echo "Y6-regfloor: drawshot FAIL" >&2; FAIL=1
fi
release

take_slot
if sh tools/tests/wsdrawshot.sh out/Y6-reg-wsdrawshot > out/Y6-reg-wsdrawshot-run.log 2>&1; then
    echo "Y6-regfloor: wsdrawshot PASS (out/Y6-reg-wsdrawshot)"
else
    echo "Y6-regfloor: wsdrawshot FAIL" >&2; FAIL=1
fi
release

take_slot
if tools/xnu-boot.sh --no-build \
        --serial-expect 'login: ' \
        --serial-input tools/tests/mu-login-serial.txt \
        --secs 600 --out out/Y6-reg-mulogin > out/Y6-reg-mulogin-run.log 2>&1 &&
   grep -aq 'MU-SHELL-LATE-56' out/Y6-reg-mulogin/serial.log; then
    echo "Y6-regfloor: mu-login PASS (out/Y6-reg-mulogin)"
else
    echo "Y6-regfloor: mu-login FAIL" >&2; FAIL=1
fi
release

for d in out/Y6-reg-mulogin out/Y6-reg-drawshot out/Y6-reg-wsdrawshot; do
    rm -rf "$d/root.img" "$d/vars.fd" "$d/fat" "$d/root"
done
exit "$FAIL"
