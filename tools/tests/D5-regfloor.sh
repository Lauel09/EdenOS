#!/bin/sh
# D5 regression floor (COMMON.md section 4, leg 2):
#   drawshot.sh, wsdrawshot.sh, multi-user login boot.
# Takes/releases a shared bootslot around each boot.  D5 changes only the
# host-binary test suite, so these boots check that nothing regressed.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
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
        echo "D5-regfloor: waiting for a boot slot $(date +%H:%M:%S)"
        sleep 20
    done
    printf 'D5 %s %s regfloor\n' "$$" "$(date +%s)" > "$COORD/$SLOT/owner"
    printf 'D5-regfloor: took %s\n' "$SLOT"
}

FAIL=0
take_slot
if sh tools/tests/drawshot.sh out/D5-reg-draw > out/D5-reg-draw-run.log 2>&1; then
    echo 'D5-regfloor: drawshot PASS (out/D5-reg-draw)'
else
    echo 'D5-regfloor: drawshot FAIL (see out/D5-reg-draw-run.log)' >&2; FAIL=1
fi
release

take_slot
if sh tools/tests/wsdrawshot.sh out/D5-reg-wsdraw > out/D5-reg-wsdraw-run.log 2>&1; then
    echo 'D5-regfloor: wsdrawshot PASS (out/D5-reg-wsdraw)'
else
    echo 'D5-regfloor: wsdrawshot FAIL (see out/D5-reg-wsdraw-run.log)' >&2; FAIL=1
fi
release

take_slot
if tools/xnu-boot.sh --no-build --fast \
        --serial-expect 'login: ' \
        --serial-input tools/tests/mu-login-serial.txt \
        --secs 600 --out out/D5-reg-mulogin > out/D5-reg-mulogin-run.log 2>&1 &&
   grep -aq 'MU-SHELL-LATE-56' out/D5-reg-mulogin/serial.log; then
    echo 'D5-regfloor: mu-login PASS (out/D5-reg-mulogin)'
else
    echo 'D5-regfloor: mu-login FAIL (see out/D5-reg-mulogin-run.log)' >&2; FAIL=1
fi
release
trap - EXIT HUP INT TERM

for d in out/D5-reg-draw out/D5-reg-wsdraw out/D5-reg-mulogin; do
    rm -rf "$d/root.img" "$d/vars.fd" "$d/fat" "$d/root"
done
[ "$FAIL" = 0 ] || { echo 'D5-regfloor: FAILED' >&2; exit 1; }
echo 'D5-regfloor: PASS (drawshot + wsdrawshot + mu-login)'
