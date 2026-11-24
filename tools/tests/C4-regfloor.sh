#!/bin/bash
# C4 regression floor (COMMON 4): drawshot + wsdrawshot + multi-user login,
# private build, ONE shared bootslot lock, every boot in the FOREGROUND.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
COORD=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")/coord
cd "$ROOT" || exit 2
export XNU_BOOT_FAST=1
SLOT=""
cleanup() {
    if [ -n "$SLOT" ]; then
        rm -f "$COORD/$SLOT/owner"; rmdir "$COORD/$SLOT" 2>/dev/null || true
    fi
    rm -rf out/C4-reg-draw/root.img out/C4-reg-draw/vars.fd \
           out/C4-reg-draw/fat out/C4-reg-draw/root \
           out/C4-reg-wsdraw/root.img out/C4-reg-wsdraw/vars.fd \
           out/C4-reg-wsdraw/fat out/C4-reg-wsdraw/root \
           out/C4-reg-login/root.img out/C4-reg-login/vars.fd \
           out/C4-reg-login/fat out/C4-reg-login/root 2>/dev/null || true
}
trap cleanup EXIT HUP INT TERM

free=$(df -g "$ROOT" | awk 'NR==2{print $4}')
[ "${free:-0}" -ge 10 ] || { echo "C4-regfloor: disk under 10 GB, refusing"; exit 2; }
until mkdir "$COORD/bootslot.1" 2>/dev/null || mkdir "$COORD/bootslot.2" 2>/dev/null \
      || mkdir "$COORD/bootslot.3" 2>/dev/null; do sleep 20; done
for n in 1 2 3; do [ -f "$COORD/bootslot.$n/owner" ] || { SLOT=bootslot.$n; break; }; done
[ -n "$SLOT" ] || { echo "C4-regfloor: FAIL no free bootslot"; exit 1; }
echo "C4 $(date +%s) regfloor" > "$COORD/$SLOT/owner"
echo "C4-regfloor: using $SLOT"

rc=0
sh tools/tests/drawshot.sh   out/C4-reg-draw || rc=1
sh tools/tests/wsdrawshot.sh out/C4-reg-wsdraw || rc=1
tools/xnu-boot.sh --fast --serial-expect 'login: ' \
    --serial-input tools/tests/mu-login-serial.txt \
    --stop-on '^MU-SHELL-LATE-56' \
    --secs 700 --out out/C4-reg-login > out/C4-reg-login-run.log 2>&1 || rc=1
grep -a -q '^MU-SHELL-LATE-56' out/C4-reg-login/serial.log || rc=1

echo "C4-regfloor rc=$rc (out/C4-reg-draw, out/C4-reg-wsdraw, out/C4-reg-login)"
exit "$rc"
