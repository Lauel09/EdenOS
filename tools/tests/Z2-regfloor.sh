#!/bin/sh
# Z2 regression floor (COMMON.md section 4):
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
    printf 'Z2 %s %s regfloor\n' "$$" "$(date +%s)" > "$COORD/$SLOT/owner"
    printf 'Z2-regfloor: took %s\n' "$SLOT"
}

FAIL=0
take_slot
if sh tools/tests/drawshot.sh out/Z2-drawshot > out/Z2-drawshot-run.log 2>&1; then
    echo 'Z2-regfloor: drawshot PASS (out/Z2-drawshot)'
else
    echo 'Z2-regfloor: drawshot FAIL (see out/Z2-drawshot-run.log)' >&2; FAIL=1
fi
release

take_slot
if sh tools/tests/wsdrawshot.sh out/Z2-wsdrawshot > out/Z2-wsdrawshot-run.log 2>&1; then
    echo 'Z2-regfloor: wsdrawshot PASS (out/Z2-wsdrawshot)'
else
    echo 'Z2-regfloor: wsdrawshot FAIL (see out/Z2-wsdrawshot-run.log)' >&2; FAIL=1
fi
release

take_slot
if tools/xnu-boot.sh --no-build \
        --serial-expect 'login: ' \
        --serial-input tools/tests/mu-login-serial.txt \
        --secs 600 --out out/Z2-mulogin > out/Z2-mulogin-run.log 2>&1 &&
   grep -aq 'MU-SHELL-LATE-56' out/Z2-mulogin/serial.log; then
    echo 'Z2-regfloor: mu-login PASS (out/Z2-mulogin)'
else
    echo 'Z2-regfloor: mu-login FAIL (see out/Z2-mulogin-run.log)' >&2; FAIL=1
fi
release
trap - EXIT HUP INT TERM

for d in out/Z2-drawshot out/Z2-wsdrawshot out/Z2-mulogin; do
    rm -rf "$d/root.img" "$d/vars.fd" "$d/fat" "$d/root"
done
[ "$FAIL" = 0 ] || { echo 'Z2-regfloor: FAILED' >&2; exit 1; }
echo 'Z2-regfloor: PASS (drawshot + wsdrawshot + mu-login)'
