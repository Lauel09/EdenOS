#!/bin/sh
# B4 regression floor (COMMON section 4), using only B4-owned out dirs.
# Runs drawshot, wsdrawshot and a multi-user login boot, each in the foreground
# under a shared bootslot, then cleans heavy artifacts.  Records out dirs.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
COORD=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")/coord
cd "$ROOT" || exit 2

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
    until mkdir "$COORD/bootslot.1" 2>/dev/null \
       || mkdir "$COORD/bootslot.2" 2>/dev/null \
       || mkdir "$COORD/bootslot.3" 2>/dev/null; do sleep 20; done
    for n in 1 2 3; do
        if [ ! -f "$COORD/bootslot.$n/owner" ] 2>/dev/null; then
            SLOT=bootslot.$n; echo "B4 $(date +%s) floor" > "$COORD/$SLOT/owner"; break
        fi
    done
    [ -n "$SLOT" ] || { echo 'B4-floor: no free slot' >&2; exit 2; }
}

free=$(df -g "$ROOT" | awk 'NR==2{print $4}')
if [ "${free:-0}" -lt 10 ]; then
    echo "B4-floor: disk under 10 GB ($free), refusing to boot" >&2; exit 2
fi

FAIL=0
take_slot
if sh tools/tests/drawshot.sh out/B4-floor-draw > out/B4-floor-draw.run.log 2>&1; then
    echo 'B4-floor: drawshot PASS (out/B4-floor-draw)'
else
    echo 'B4-floor: drawshot FAIL (out/B4-floor-draw.run.log)' >&2; FAIL=1
fi
release

take_slot
if sh tools/tests/wsdrawshot.sh out/B4-floor-wsdraw > out/B4-floor-wsdraw.run.log 2>&1; then
    echo 'B4-floor: wsdrawshot PASS (out/B4-floor-wsdraw)'
else
    echo 'B4-floor: wsdrawshot FAIL (out/B4-floor-wsdraw.run.log)' >&2; FAIL=1
fi
release

take_slot
if tools/xnu-boot.sh --no-build --serial-expect 'login: ' \
        --serial-input tools/tests/mu-login-serial.txt \
        --stop-on 'MU-SHELL-LATE-56' \
        --secs 600 --out out/B4-floor-mulogin > out/B4-floor-mulogin.run.log 2>&1 \
   && grep -a -q 'MU-SHELL-LATE-56' out/B4-floor-mulogin/serial.log; then
    echo 'B4-floor: mu-login PASS (out/B4-floor-mulogin)'
else
    echo 'B4-floor: mu-login FAIL (out/B4-floor-mulogin.run.log)' >&2; FAIL=1
fi
release
trap - EXIT HUP INT TERM

for d in out/B4-floor-draw out/B4-floor-wsdraw out/B4-floor-mulogin; do
    rm -rf "$ROOT/$d/root.img" "$ROOT/$d/vars.fd" "$ROOT/$d/fat" "$ROOT/$d/root"
done
[ "$FAIL" -eq 0 ] || { echo 'B4-FLOOR: FAILED' >&2; exit 1; }
echo 'B4-FLOOR: PASS (drawshot + wsdrawshot + mu-login)'
