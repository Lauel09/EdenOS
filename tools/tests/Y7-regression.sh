#!/bin/bash
# Y7 regression floor (COMMON §4): drawshot + wsdrawshot + multi-user login,
# with the private build, under ONE shared bootslot lock (foreground).
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
COORD=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")/coord
cd "$ROOT" || exit 2
export XNU_BOOT_FAST=1
SLOT=""
cleanup() {
    [ -z "$SLOT" ] || { rm -f "$COORD/$SLOT/owner"; rmdir "$COORD/$SLOT" 2>/dev/null || true; }
}
trap cleanup EXIT HUP INT TERM
until mkdir "$COORD/bootslot.1" 2>/dev/null || mkdir "$COORD/bootslot.2" 2>/dev/null \
      || mkdir "$COORD/bootslot.3" 2>/dev/null; do sleep 20; done
for n in 1 2 3; do
    [ -f "$COORD/bootslot.$n/owner" ] || { SLOT=bootslot.$n; break; }
done
[ -n "$SLOT" ] || { echo "Y7-regression: FAIL no free bootslot"; exit 1; }
echo "Y7 $(date +%s) regfloor" > "$COORD/$SLOT/owner"
echo "Y7-regression: using $SLOT"

rc=0
sh tools/tests/drawshot.sh   out/Y7-reg-draw || rc=1
sh tools/tests/wsdrawshot.sh out/Y7-reg-wsdraw || rc=1
sh tools/xnu-boot.sh --fast --serial-expect 'login: ' \
    --serial-input tools/tests/mu-login-serial.txt \
    --stop-on '^MU-SHELL-LATE-56' \
    --secs 700 --out out/Y7-reg-login > out/Y7-reg-login-run.log 2>&1 || rc=1
grep -a -q '^MU-SHELL-LATE-56' out/Y7-reg-login/serial.log || rc=1

echo "Y7-regression rc=$rc (out/Y7-reg-draw, out/Y7-reg-wsdraw, out/Y7-reg-login)"
exit "$rc"
