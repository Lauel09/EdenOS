#!/bin/sh
# C2 regression floor (COMMON.md section 4), with C2-owned out dirs.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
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
    printf 'C2 %s %s regfloor\n' "$$" "$(date +%s)" > "$COORD/$SLOT/owner"
    echo "C2-regfloor: took $SLOT"
}

FAIL=0
take_slot
if sh tools/tests/drawshot.sh out/C2-drawshot > out/C2-drawshot-run.log 2>&1; then
    echo 'C2-regfloor: drawshot PASS (out/C2-drawshot)'
else
    echo 'C2-regfloor: drawshot FAIL (see out/C2-drawshot-run.log)' >&2; FAIL=1
fi
release

take_slot
if sh tools/tests/wsdrawshot.sh out/C2-wsdrawshot > out/C2-wsdrawshot-run.log 2>&1; then
    echo 'C2-regfloor: wsdrawshot PASS (out/C2-wsdrawshot)'
else
    echo 'C2-regfloor: wsdrawshot FAIL (see out/C2-wsdrawshot-run.log)' >&2; FAIL=1
fi
release

take_slot
if tools/xnu-boot.sh --no-build \
        --serial-expect 'login: ' \
        --serial-input tools/tests/mu-login-serial.txt \
        --secs 600 --out out/C2-mulogin > out/C2-mulogin-run.log 2>&1 &&
   grep -aq 'MU-SHELL-LATE-56' out/C2-mulogin/serial.log; then
    echo 'C2-regfloor: mu-login PASS (out/C2-mulogin)'
else
    echo 'C2-regfloor: mu-login FAIL (see out/C2-mulogin-run.log)' >&2; FAIL=1
fi
release
trap - EXIT HUP INT TERM

if [ "$FAIL" -ne 0 ]; then echo 'C2-REGFLOOR: FAIL' >&2; exit 1; fi
echo 'C2-REGFLOOR: PASS'
