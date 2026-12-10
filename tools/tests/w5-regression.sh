#!/bin/sh
# W5: run the COMMON §4 regression floor under one shared QEMU bootslot lock.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
COORD=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")/coord
cd "$ROOT" || exit 2
# Avoid the flaky ACPICPU::start stall under load for every gate boot,
# including drawshot.sh / wsdrawshot.sh which hard-code their own flags.
export XNU_BOOT_FAST=1
SLOT=""
cleanup() {
    [ -z "$SLOT" ] || { rm -f "$COORD/$SLOT/owner"; rmdir "$COORD/$SLOT" 2>/dev/null || true; }
}
trap cleanup EXIT HUP INT TERM
# Z8: bounded wait with a specific error (the old loop used only slots 1-2
# and hung forever when coord/ was wrong or both were held).
SLOT=$(Z8_BOOTSLOT_TIMEOUT=${Z8_BOOTSLOT_TIMEOUT:-1800} \
       sh "$ROOT/tools/tests/Z8-bootslot.sh" "$COORD" 'W5') || {
    echo "w5-regression: could not take a bootslot" >&2; exit 2; }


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
