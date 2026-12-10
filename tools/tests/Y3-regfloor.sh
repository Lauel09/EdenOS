#!/bin/sh
# Y3-regfloor.sh -- COMMON.md section 4 regression floor for Y3:
#   drawshot.sh, wsdrawshot.sh, and a multi-user login boot.
# Each boot takes a shared bootslot and always releases it.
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
                SLOT=bootslot.$s
                printf 'Y3 %s\n' "$(date +%s)" > "$COORD/$SLOT/owner"
                return
            fi
        done
        echo "Y3 regfloor: waiting for bootslot"
        sleep 20
    done
}

FAIL=0
for gate in drawshot wsdrawshot; do
    take_slot
    echo "Y3 regfloor: $gate start $(date +%s)"
    if sh "tools/tests/$gate.sh" "out/Y3-$gate" > "out/Y3-$gate-run.log" 2>&1; then
        echo "Y3 regfloor: $gate PASS (out/Y3-$gate)"
    else
        echo "Y3 regfloor: $gate FAIL (see out/Y3-$gate-run.log)" >&2
        FAIL=1
    fi
    release
done

take_slot
echo "Y3 regfloor: mu-login start $(date +%s)"
if tools/xnu-boot.sh --no-build \
        --serial-expect 'login: ' \
        --serial-input tools/tests/mu-login-serial.txt \
        --secs 600 --out out/Y3-mulogin > out/Y3-mulogin-run.log 2>&1 &&
   grep -aq 'MU-SHELL-LATE-56' out/Y3-mulogin/serial.log; then
    echo "Y3 regfloor: mu-login PASS (out/Y3-mulogin)"
else
    echo "Y3 regfloor: mu-login FAIL (see out/Y3-mulogin-run.log)" >&2
    FAIL=1
fi
release

for d in drawshot wsdrawshot mulogin; do
    rm -rf "out/Y3-$d/root.img" "out/Y3-$d/vars.fd" "out/Y3-$d/fat" "out/Y3-$d/root"
done

[ "$FAIL" = 0 ] || { echo "Y3 regfloor: FAILED" >&2; exit 1; }
echo "Y3 regfloor: PASS (drawshot, wsdrawshot, mu-login)"
