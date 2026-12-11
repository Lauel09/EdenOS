#!/bin/sh
# A8 regression floor (COMMON.md section 4): drawshot, wsdrawshot, and a
# multi-user login boot.  Each boot holds a shared QEMU bootslot.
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
        for s in 1 2 3; do
            if mkdir "$COORD/bootslot.$s" 2>/dev/null; then
                SLOT="bootslot.$s"; printf 'A8 %s %s regfloor\n' "$$" "$(date +%s)" \
                    > "$COORD/$SLOT/owner"; return
            fi
        done
        sleep 20
    done
}

FAIL=0
take_slot
if sh tools/tests/drawshot.sh out/A8-drawshot > out/A8-drawshot-run.log 2>&1; then
    echo 'A8-regfloor: drawshot PASS (out/A8-drawshot)'
else
    echo 'A8-regfloor: drawshot FAIL (out/A8-drawshot-run.log)' >&2; FAIL=1
fi
release

take_slot
if sh tools/tests/wsdrawshot.sh out/A8-wsdrawshot > out/A8-wsdrawshot-run.log 2>&1; then
    echo 'A8-regfloor: wsdrawshot PASS (out/A8-wsdrawshot)'
else
    echo 'A8-regfloor: wsdrawshot FAIL (out/A8-wsdrawshot-run.log)' >&2; FAIL=1
fi
release

take_slot
if tools/xnu-boot.sh --no-build --serial-expect 'login: ' \
        --serial-input tools/tests/mu-login-serial.txt \
        --stop-on 'MU-SHELL-LATE-56' \
        --secs 600 --out out/A8-mulogin > out/A8-mulogin-run.log 2>&1 &&
   grep -aq 'MU-SHELL-LATE-56' out/A8-mulogin/serial.log; then
    echo 'A8-regfloor: mu-login PASS (out/A8-mulogin)'
else
    echo 'A8-regfloor: mu-login FAIL (out/A8-mulogin-run.log)' >&2; FAIL=1
fi
release
trap - EXIT HUP INT TERM

[ "$FAIL" = 0 ] || { echo 'A8-regfloor: FAILED' >&2; exit 1; }
echo 'A8-regfloor: PASS'
