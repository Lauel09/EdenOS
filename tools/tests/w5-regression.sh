#!/bin/sh
# W5: run the COMMON §4 regression floor under one shared QEMU bootslot lock.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
COORD=/Users/ariya/Documents/ravyn-os-test/coord
cd "$ROOT" || exit 2
# Avoid the flaky ACPICPU::start stall under load for every gate boot,
# including drawshot.sh / wsdrawshot.sh which hard-code their own flags.
export XNU_BOOT_FAST=1
SLOT=""
cleanup() {
    [ -z "$SLOT" ] || { rm -f "$COORD/$SLOT/owner"; rmdir "$COORD/$SLOT" 2>/dev/null || true; }
}
trap cleanup EXIT HUP INT TERM
until mkdir "$COORD/bootslot.1" 2>/dev/null || mkdir "$COORD/bootslot.2" 2>/dev/null; do
    sleep 3
done
if [ -f "$COORD/bootslot.1/owner" ] 2>/dev/null; then SLOT=bootslot.2; else SLOT=bootslot.1; fi
echo W5 > "$COORD/$SLOT/owner"

rc=0
sh tools/tests/drawshot.sh out/W5-reg-draw || rc=1
sh tools/tests/wsdrawshot.sh out/W5-reg-wsdraw || rc=1
# Multi-user login boot: the regression floor's third leg.
sh tools/xnu-boot.sh --fast --serial-expect 'login: ' \
    --serial-input tools/tests/mu-login-serial.txt \
    --stop-on '^MU-SHELL-LATE-56' \
    --secs 600 --out out/W5-reg-login > out/W5-reg-login-run.log 2>&1 || rc=1
grep -a -q '^MU-SHELL-LATE-56' out/W5-reg-login/serial.log || rc=1
echo "w5-regression rc=$rc"
exit "$rc"
