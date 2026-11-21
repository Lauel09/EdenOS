#!/bin/sh
# W1 COMMON.md section 4 regression floor, each boot under a shared bootslot:
#   drawshot (CoreGraphics pixels), wsdrawshot (WS compositor), multi-user login.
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
        sleep 3
    done
    echo "W1 $(date +%s) regfloor" > "$COORD/$SLOT/owner"
    echo "w1-regfloor: took $SLOT"
}

FAIL=0

take_slot
if sh tools/tests/drawshot.sh out/W1-reg-drawshot > out/W1-reg-drawshot-run.log 2>&1; then
    echo "w1-regfloor: drawshot PASS (out/W1-reg-drawshot)"
else
    echo "w1-regfloor: drawshot FAIL" >&2; FAIL=1
fi
release

take_slot
if sh tools/tests/wsdrawshot.sh out/W1-reg-wsdrawshot > out/W1-reg-wsdrawshot-run.log 2>&1; then
    echo "w1-regfloor: wsdrawshot PASS (out/W1-reg-wsdrawshot)"
else
    echo "w1-regfloor: wsdrawshot FAIL" >&2; FAIL=1
fi
release

take_slot
if tools/xnu-boot.sh --no-build \
        --serial-expect 'login: ' \
        --serial-input tools/tests/mu-login-serial.txt \
        --secs 600 --out out/W1-reg-mulogin > out/W1-reg-mulogin-run.log 2>&1 &&
   grep -aq 'MU-SHELL-LATE-56' out/W1-reg-mulogin/serial.log; then
    echo "w1-regfloor: mu-login PASS (out/W1-reg-mulogin)"
else
    echo "w1-regfloor: mu-login FAIL" >&2; FAIL=1
fi
release

rm -rf out/W1-reg-mulogin/root.img out/W1-reg-mulogin/vars.fd \
       out/W1-reg-mulogin/fat out/W1-reg-mulogin/root
exit $FAIL
