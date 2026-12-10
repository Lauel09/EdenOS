#!/bin/sh
# D3 regression floor (COMMON.md section 4): drawshot, wsdrawshot and a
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
        for n in 1 2 3; do
            d="$COORD/bootslot.$n"
            # A slot left behind without an owner blocks plain mkdir forever.
            if [ -d "$d" ] && [ ! -e "$d/owner" ] &&
               printf 'D3 %s %s regfloor\n' "$$" "$(date +%s)" > "$d/owner" 2>/dev/null; then
                SLOT="bootslot.$n"; break
            fi
            if mkdir "$d" 2>/dev/null; then SLOT="bootslot.$n"; break; fi
        done
        [ -n "$SLOT" ] && break
        sleep 20
    done
    printf 'D3 %s %s regfloor\n' "$$" "$(date +%s)" > "$COORD/$SLOT/owner"
    printf 'D3-regfloor: took %s\n' "$SLOT"
}
check_disk() {
    free=$(df -g "$RT" | awk 'NR==2{print $4}')
    [ "${free:-0}" -ge 10 ] || { echo "D3-regfloor: disk $free GB (<10), waiting 300s" >&2; sleep 300; }
}

FAIL=0
check_disk
take_slot
if sh tools/tests/drawshot.sh out/D3-reg-draw > out/D3-reg-draw-run.log 2>&1; then
    echo 'D3-regfloor: drawshot PASS (out/D3-reg-draw)'
else
    echo 'D3-regfloor: drawshot FAIL (see out/D3-reg-draw-run.log)' >&2; FAIL=1
fi
release

check_disk
take_slot
if sh tools/tests/wsdrawshot.sh out/D3-reg-wsdraw > out/D3-reg-wsdraw-run.log 2>&1; then
    echo 'D3-regfloor: wsdrawshot PASS (out/D3-reg-wsdraw)'
else
    echo 'D3-regfloor: wsdrawshot FAIL (see out/D3-reg-wsdraw-run.log)' >&2; FAIL=1
fi
release

check_disk
take_slot
if tools/xnu-boot.sh --no-build \
        --serial-expect 'login: ' \
        --serial-input tools/tests/mu-login-serial.txt \
        --secs 600 --out out/D3-reg-login > out/D3-reg-login-run.log 2>&1 &&
   grep -aq 'MU-SHELL-LATE-56' out/D3-reg-login/serial.log; then
    echo 'D3-regfloor: mu-login PASS (out/D3-reg-login)'
else
    echo 'D3-regfloor: mu-login FAIL (see out/D3-reg-login-run.log)' >&2; FAIL=1
fi
release
trap - EXIT HUP INT TERM

for d in out/D3-reg-draw out/D3-reg-wsdraw out/D3-reg-login; do
    rm -rf "$d/root.img" "$d/vars.fd" "$d/fat" "$d/root"
done
[ "$FAIL" = 0 ] || { echo 'D3-regfloor: FAILED' >&2; exit 1; }
echo 'D3-regfloor: PASS (drawshot + wsdrawshot + mu-login)'
