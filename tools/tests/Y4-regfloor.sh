#!/bin/sh
# Y4 regression floor (COMMON.md section 4):
#   drawshot.sh, wsdrawshot.sh, multi-user login boot.
# Takes/releases a shared bootslot around each boot (COMMON section 2).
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
    printf 'Y4 %s %s regfloor\n' "$$" "$(date +%s)" > "$COORD/$SLOT/owner"
    printf 'Y4-regfloor: took %s\n' "$SLOT"
}

FAIL=0
take_slot
if sh tools/tests/drawshot.sh out/Y4-drawshot > out/Y4-drawshot-run.log 2>&1; then
    echo 'Y4-regfloor: drawshot PASS (out/Y4-drawshot)'
else
    echo 'Y4-regfloor: drawshot FAIL (see out/Y4-drawshot-run.log)' >&2; FAIL=1
fi
release

take_slot
if sh tools/tests/wsdrawshot.sh out/Y4-wsdrawshot > out/Y4-wsdrawshot-run.log 2>&1; then
    echo 'Y4-regfloor: wsdrawshot PASS (out/Y4-wsdrawshot)'
else
    echo 'Y4-regfloor: wsdrawshot FAIL (see out/Y4-wsdrawshot-run.log)' >&2; FAIL=1
fi
release

take_slot
if tools/xnu-boot.sh --no-build \
        --serial-expect 'login: ' \
        --serial-input tools/tests/mu-login-serial.txt \
        --secs 600 --out out/Y4-mulogin > out/Y4-mulogin-run.log 2>&1 &&
   grep -aq 'MU-SHELL-LATE-56' out/Y4-mulogin/serial.log; then
    echo 'Y4-regfloor: mu-login PASS (out/Y4-mulogin)'
else
    echo 'Y4-regfloor: mu-login FAIL (see out/Y4-mulogin-run.log)' >&2; FAIL=1
fi
release
trap - EXIT HUP INT TERM

for d in out/Y4-drawshot out/Y4-wsdrawshot out/Y4-mulogin; do
    rm -rf "$d/root.img" "$d/vars.fd" "$d/fat" "$d/root"
done
[ "$FAIL" = 0 ] || { echo 'Y4-regfloor: FAILED' >&2; exit 1; }
echo 'Y4-regfloor: PASS (drawshot + wsdrawshot + mu-login)'
