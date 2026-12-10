#!/bin/sh
# Z1 regression floor (COMMON.md section 4):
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
    printf 'Z1 %s %s regfloor\n' "$$" "$(date +%s)" > "$COORD/$SLOT/owner"
    printf 'Z1-regfloor: took %s\n' "$SLOT"
}

FAIL=0
take_slot
if sh tools/tests/drawshot.sh out/Z1-reg-drawshot > out/Z1-reg-drawshot-run.log 2>&1; then
    echo 'Z1-regfloor: drawshot PASS (out/Z1-reg-drawshot)'
else
    echo 'Z1-regfloor: drawshot FAIL (see out/Z1-reg-drawshot-run.log)' >&2; FAIL=1
fi
release

take_slot
if sh tools/tests/wsdrawshot.sh out/Z1-reg-wsdrawshot > out/Z1-reg-wsdrawshot-run.log 2>&1; then
    echo 'Z1-regfloor: wsdrawshot PASS (out/Z1-reg-wsdrawshot)'
else
    echo 'Z1-regfloor: wsdrawshot FAIL (see out/Z1-reg-wsdrawshot-run.log)' >&2; FAIL=1
fi
release

take_slot
if tools/xnu-boot.sh --no-build \
        --serial-expect 'login: ' \
        --serial-input tools/tests/mu-login-serial.txt \
        --secs 600 --out out/Z1-reg-mulogin > out/Z1-reg-mulogin-run.log 2>&1 &&
   grep -aq 'MU-SHELL-LATE-56' out/Z1-reg-mulogin/serial.log; then
    echo 'Z1-regfloor: mu-login PASS (out/Z1-reg-mulogin)'
else
    echo 'Z1-regfloor: mu-login FAIL (see out/Z1-reg-mulogin-run.log)' >&2; FAIL=1
fi
release
trap - EXIT HUP INT TERM

for d in out/Z1-reg-drawshot out/Z1-reg-wsdrawshot out/Z1-reg-mulogin; do
    rm -rf "$d/root.img" "$d/vars.fd" "$d/fat" "$d/root"
done
[ "$FAIL" = 0 ] || { echo 'Z1-regfloor: FAILED' >&2; exit 1; }
echo 'Z1-regfloor: PASS (drawshot + wsdrawshot + mu-login)'
