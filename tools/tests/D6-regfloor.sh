#!/bin/sh
# D6 regression floor (COMMON.md section 4): drawshot, wsdrawshot,
# multi-user login boot.  D6-named out dirs avoid colliding with other
# workers; each boot takes/releases a shared bootslot in the foreground.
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
        for n in 1 2 3; do
            if mkdir "$COORD/bootslot.$n" 2>/dev/null; then
                SLOT=bootslot.$n; break
            fi
        done
        [ -n "$SLOT" ] && break
        sleep 20
    done
    printf 'D6 %s %s regfloor\n' "$$" "$(date +%s)" > "$COORD/$SLOT/owner"
    echo "D6-regfloor: took $SLOT"
}
free=$(df -g "$ROOT" | awk 'NR==2{print $4}')
[ "${free:-0}" -ge 10 ] || { echo "D6-regfloor: disk low (${free} GB)" >&2; exit 1; }

FAIL=0
take_slot
if sh tools/tests/drawshot.sh out/D6-reg-drawshot > out/D6-reg-drawshot-run.log 2>&1; then
    echo 'D6-regfloor: drawshot PASS (out/D6-reg-drawshot)'
else
    echo 'D6-regfloor: drawshot FAIL (see out/D6-reg-drawshot-run.log)' >&2; FAIL=1
fi
release

take_slot
if sh tools/tests/wsdrawshot.sh out/D6-reg-wsdrawshot > out/D6-reg-wsdrawshot-run.log 2>&1; then
    echo 'D6-regfloor: wsdrawshot PASS (out/D6-reg-wsdrawshot)'
else
    echo 'D6-regfloor: wsdrawshot FAIL (see out/D6-reg-wsdrawshot-run.log)' >&2; FAIL=1
fi
release

take_slot
if tools/xnu-boot.sh --no-build --fast \
        --serial-expect 'login: ' \
        --serial-input tools/tests/mu-login-serial.txt \
        --secs 600 --out out/D6-reg-mulogin > out/D6-reg-mulogin-run.log 2>&1 &&
   grep -aq 'MU-SHELL-LATE-56' out/D6-reg-mulogin/serial.log; then
    echo 'D6-regfloor: mu-login PASS (out/D6-reg-mulogin)'
else
    echo 'D6-regfloor: mu-login FAIL (see out/D6-reg-mulogin-run.log)' >&2; FAIL=1
fi
release

for d in out/D6-reg-drawshot out/D6-reg-wsdrawshot out/D6-reg-mulogin; do
    rm -rf "$d/root.img" "$d/vars.fd" "$d/fat" "$d/root"
done
[ "$FAIL" = 0 ] || { echo 'D6-regfloor: FAILED' >&2; exit 1; }
echo 'D6-regfloor: PASS (drawshot + wsdrawshot + mu-login)'
