#!/bin/bash
# X4 regression floor (COMMON §4): drawshot + multi-user login boot,
# with the private build, under one shared bootslot lock (foreground).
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
until mkdir "$COORD/bootslot.1" 2>/dev/null || mkdir "$COORD/bootslot.2" 2>/dev/null; do
    sleep 20
done
if [ -f "$COORD/bootslot.1/owner" ] 2>/dev/null; then SLOT=bootslot.2; else SLOT=bootslot.1; fi
echo "X4 $(date +%s)" > "$COORD/$SLOT/owner"

rc=0
sh tools/tests/drawshot.sh out/X4-reg-draw || rc=1
sh tools/xnu-boot.sh --fast --serial-expect 'login: ' \
    --serial-input tools/tests/mu-login-serial.txt \
    --stop-on '^MU-SHELL-LATE-56' \
    --secs 600 --out out/X4-reg-login > out/X4-reg-login-run.log 2>&1 || rc=1
grep -a -q '^MU-SHELL-LATE-56' out/X4-reg-login/serial.log || rc=1
echo "X4-regression rc=$rc (drawshot out/X4-reg-draw, login out/X4-reg-login)"
exit "$rc"
