#!/bin/sh
# B3 regression floor (COMMON.md section 4), with B3-owned out dirs.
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
    printf 'B3 %s %s regfloor\n' "$$" "$(date +%s)" > "$COORD/$SLOT/owner"
    echo "B3-regfloor: took $SLOT"
}

FAIL=0
take_slot
if sh tools/tests/drawshot.sh out/B3-drawshot > out/B3-drawshot-run.log 2>&1; then
    echo 'B3-regfloor: drawshot PASS (out/B3-drawshot)'
else
    echo 'B3-regfloor: drawshot FAIL (see out/B3-drawshot-run.log)' >&2; FAIL=1
fi
release

take_slot
if sh tools/tests/wsdrawshot.sh out/B3-wsdrawshot > out/B3-wsdrawshot-run.log 2>&1; then
    echo 'B3-regfloor: wsdrawshot PASS (out/B3-wsdrawshot)'
else
    echo 'B3-regfloor: wsdrawshot FAIL (see out/B3-wsdrawshot-run.log)' >&2; FAIL=1
fi
release

take_slot
if tools/xnu-boot.sh --no-build \
        --serial-expect 'login: ' \
        --serial-input tools/tests/mu-login-serial.txt \
        --stop-on 'MU-SHELL-LATE-56' \
        --secs 600 --out out/B3-mulogin > out/B3-mulogin-run.log 2>&1 &&
   grep -aq 'MU-SHELL-LATE-56' out/B3-mulogin/serial.log; then
    echo 'B3-regfloor: mu-login PASS (out/B3-mulogin)'
else
    echo 'B3-regfloor: mu-login FAIL (see out/B3-mulogin-run.log)' >&2; FAIL=1
fi
release
trap - EXIT HUP INT TERM

if [ "$FAIL" -ne 0 ]; then echo 'B3-REGFLOOR: FAIL' >&2; exit 1; fi
echo 'B3-REGFLOOR: PASS'
