#!/bin/sh
# C10 regression floor (COMMON.md section 4): drawshot, wsdrawshot and a
# multi-user login boot.  Every boot is foreground under a shared bootslot.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
COORD=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")/coord
RT=$(dirname "$COORD")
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
    printf 'C10 %s %s regfloor\n' "$$" "$(date +%s)" > "$COORD/$SLOT/owner"
    printf 'C10-regfloor: took %s\n' "$SLOT"
}
check_disk() {
    free=$(df -g "$RT" | awk 'NR==2{print $4}')
    [ "${free:-0}" -ge 10 ] || { echo "C10-regfloor: disk $free GB (<10), waiting 300s" >&2; sleep 300; }
}

FAIL=0
check_disk
take_slot
if sh tools/tests/drawshot.sh out/C10-reg-draw > out/C10-reg-draw-run.log 2>&1; then
    echo 'C10-regfloor: drawshot PASS (out/C10-reg-draw)'
else
    echo 'C10-regfloor: drawshot FAIL (see out/C10-reg-draw-run.log)' >&2; FAIL=1
fi
release

check_disk
take_slot
if sh tools/tests/wsdrawshot.sh out/C10-reg-wsdraw > out/C10-reg-wsdraw-run.log 2>&1; then
    echo 'C10-regfloor: wsdrawshot PASS (out/C10-reg-wsdraw)'
else
    echo 'C10-regfloor: wsdrawshot FAIL (see out/C10-reg-wsdraw-run.log)' >&2; FAIL=1
fi
release

check_disk
take_slot
if tools/xnu-boot.sh --no-build \
        --serial-expect 'login: ' \
        --serial-input tools/tests/mu-login-serial.txt \
        --secs 600 --out out/C10-reg-login > out/C10-reg-login-run.log 2>&1 &&
   grep -aq 'MU-SHELL-LATE-56' out/C10-reg-login/serial.log; then
    echo 'C10-regfloor: mu-login PASS (out/C10-reg-login)'
else
    echo 'C10-regfloor: mu-login FAIL (see out/C10-reg-login-run.log)' >&2; FAIL=1
fi
release
trap - EXIT HUP INT TERM

for d in out/C10-reg-draw out/C10-reg-wsdraw out/C10-reg-login; do
    rm -rf "$d/root.img" "$d/vars.fd" "$d/fat" "$d/root"
done
[ "$FAIL" = 0 ] || { echo 'C10-regfloor: FAILED' >&2; exit 1; }
echo 'C10-regfloor: PASS (drawshot + wsdrawshot + mu-login)'
