#!/bin/sh
# A9 regression floor (COMMON.md section 4): drawshot, wsdrawshot, and a
# multi-user login boot.  Takes/releases a shared bootslot around each boot.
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
    printf 'A9 %s %s regfloor\n' "$$" "$(date +%s)" > "$COORD/$SLOT/owner"
    printf 'A9-regfloor: took %s\n' "$SLOT"
}

free=$(df -g "$ROOT" | awk 'NR==2{print $4}')
if [ "${free:-0}" -lt 10 ]; then
    echo "A9-regfloor: disk under 10 GB, refusing to boot" >&2
    exit 2
fi

FAIL=0
take_slot
if sh tools/tests/drawshot.sh out/A9-drawshot > out/A9-drawshot-run.log 2>&1; then
    echo 'A9-regfloor: drawshot PASS (out/A9-drawshot)'
else
    echo 'A9-regfloor: drawshot FAIL (see out/A9-drawshot-run.log)' >&2; FAIL=1
fi
release

take_slot
if sh tools/tests/wsdrawshot.sh out/A9-wsdrawshot > out/A9-wsdrawshot-run.log 2>&1; then
    echo 'A9-regfloor: wsdrawshot PASS (out/A9-wsdrawshot)'
else
    echo 'A9-regfloor: wsdrawshot FAIL (see out/A9-wsdrawshot-run.log)' >&2; FAIL=1
fi
release

take_slot
if tools/xnu-boot.sh --no-build \
        --serial-expect 'login: ' \
        --serial-input tools/tests/mu-login-serial.txt \
        --stop-on 'MU-SHELL-LATE-56' \
        --secs 600 --out out/A9-mulogin > out/A9-mulogin-run.log 2>&1 &&
   grep -aq 'MU-SHELL-LATE-56' out/A9-mulogin/serial.log; then
    echo 'A9-regfloor: mu-login PASS (out/A9-mulogin)'
else
    echo 'A9-regfloor: mu-login FAIL (see out/A9-mulogin-run.log)' >&2; FAIL=1
fi
release
trap - EXIT HUP INT TERM

for d in out/A9-drawshot out/A9-wsdrawshot out/A9-mulogin; do
    rm -rf "$d/root.img" "$d/vars.fd" "$d/fat" "$d/root"
done
[ "$FAIL" = 0 ] || { echo 'A9-regfloor: FAILED' >&2; exit 1; }
echo 'A9-regfloor: PASS (drawshot + wsdrawshot + mu-login)'
