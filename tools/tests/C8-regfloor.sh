#!/bin/bash
# C8 regression floor (COMMON 4): drawshot + wsdrawshot + multi-user login,
# private build, ONE shared bootslot lock, all boots in the FOREGROUND.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
COORD=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")/coord
cd "$ROOT" || exit 2
export XNU_BOOT_FAST=1
SLOT=""
cleanup() {
    if [ -n "$SLOT" ]; then
        rm -f "$COORD/$SLOT/owner"; rmdir "$COORD/$SLOT" 2>/dev/null || true
    fi
    for d in C8-reg-draw C8-reg-wsdraw C8-reg-login; do
        rm -rf "out/$d/root.img" "out/$d/vars.fd" "out/$d/fat" "out/$d/root"
    done 2>/dev/null || true
}
trap cleanup EXIT HUP INT TERM
until mkdir "$COORD/bootslot.1" 2>/dev/null || mkdir "$COORD/bootslot.2" 2>/dev/null \
      || mkdir "$COORD/bootslot.3" 2>/dev/null; do sleep 20; done
for n in 1 2 3; do [ -f "$COORD/bootslot.$n/owner" ] || { SLOT=bootslot.$n; break; }; done
[ -n "$SLOT" ] || { echo "C8-regfloor: FAIL no free bootslot"; exit 1; }
echo "C8 $(date +%s) regfloor" > "$COORD/$SLOT/owner"
echo "C8-regfloor: using $SLOT"

rc=0
sh tools/tests/drawshot.sh   out/C8-reg-draw || rc=1
sh tools/tests/wsdrawshot.sh out/C8-reg-wsdraw || rc=1
tools/xnu-boot.sh --fast --serial-expect 'login: ' \
    --serial-input tools/tests/mu-login-serial.txt \
    --stop-on '^MU-SHELL-LATE-56' \
    --secs 700 --out out/C8-reg-login > out/C8-reg-login-run.log 2>&1 || rc=1
grep -a -q '^MU-SHELL-LATE-56' out/C8-reg-login/serial.log || rc=1

echo "C8-regfloor rc=$rc (out/C8-reg-draw, out/C8-reg-wsdraw, out/C8-reg-login)"
exit "$rc"
