#!/bin/bash
# Z7 regression floor (COMMON 4): drawshot + wsdrawshot + multi-user login,
# private build, ONE shared bootslot lock, all boots in the FOREGROUND.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
COORD=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")/coord
cd "$ROOT" || exit 2
export XNU_BOOT_FAST=1
SLOT=""
cleanup() { [ -z "$SLOT" ] || { rm -f "$COORD/$SLOT/owner"; rmdir "$COORD/$SLOT" 2>/dev/null || true; }; }
trap cleanup EXIT HUP INT TERM
until mkdir "$COORD/bootslot.1" 2>/dev/null || mkdir "$COORD/bootslot.2" 2>/dev/null \
      || mkdir "$COORD/bootslot.3" 2>/dev/null; do sleep 20; done
for n in 1 2 3; do [ -f "$COORD/bootslot.$n/owner" ] || { SLOT=bootslot.$n; break; }; done
[ -n "$SLOT" ] || { echo "Z7-regfloor: FAIL no free bootslot"; exit 1; }
echo "Z7 $(date +%s) regfloor" > "$COORD/$SLOT/owner"
echo "Z7-regfloor: using $SLOT"

rc=0
sh tools/tests/drawshot.sh   out/Z7-reg-draw || rc=1
sh tools/tests/wsdrawshot.sh out/Z7-reg-wsdraw || rc=1
tools/xnu-boot.sh --fast --serial-expect 'login: ' \
    --serial-input tools/tests/mu-login-serial.txt \
    --stop-on '^MU-SHELL-LATE-56' \
    --secs 700 --out out/Z7-reg-login > out/Z7-reg-login-run.log 2>&1 || rc=1
grep -a -q '^MU-SHELL-LATE-56' out/Z7-reg-login/serial.log || rc=1

echo "Z7-regfloor rc=$rc (out/Z7-reg-draw, out/Z7-reg-wsdraw, out/Z7-reg-login)"
exit "$rc"
