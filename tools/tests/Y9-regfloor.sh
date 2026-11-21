#!/bin/sh
# Y9-regfloor.sh -- COMMON.md section 4 regression floor, with a shared
# bootslot held for each boot.  Runs in the FOREGROUND.
#
#   1. tools/tests/drawshot.sh        (CoreGraphics pixel proof)
#   2. tools/tests/wsdrawshot.sh      (WindowServer compositor proof)
#   3. multi-user login boot          (--serial-expect 'login: ')
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
cd "$ROOT" || exit 1

FAIL=0

echo "Y9-regfloor: 1/3 drawshot"
XNU_BOOT_FAST=1 sh "$HERE/Y9-boot.sh" draw \
    sh tools/tests/drawshot.sh out/Y9-draw-1 > out/Y9-draw-run.log 2>&1 || true
if grep -a -q '^DRAW-EXIT=0' out/Y9-draw-1/serial.log 2>/dev/null &&
   python3 tools/fbcheck.py out/Y9-draw-1/draw.ppm \
       --expect 80,620,96,96=ff0000:0.95 \
       --expect 1100,100,100,100=0000ff:0.95 >/dev/null 2>&1; then
    echo "Y9-regfloor: drawshot PASS (out/Y9-draw-1)"
else
    echo "Y9-regfloor: drawshot FAIL (see out/Y9-draw-run.log)" >&2
    FAIL=$((FAIL+1))
fi

echo "Y9-regfloor: 2/3 wsdrawshot"
XNU_BOOT_FAST=1 sh "$HERE/Y9-boot.sh" wsdraw \
    sh tools/tests/wsdrawshot.sh out/Y9-wsdraw-1 > out/Y9-wsdraw-run.log 2>&1 || true
if grep -a -q 'DRAW-EXIT=0' out/Y9-wsdraw-1/serial.log 2>/dev/null &&
   grep -a -q -E '(^|WindowServer\[[0-9a-f:]+\] )D16WS-DRAW-OK' \
       out/Y9-wsdraw-1/serial.log 2>/dev/null; then
    echo "Y9-regfloor: wsdrawshot PASS (out/Y9-wsdraw-1)"
else
    echo "Y9-regfloor: wsdrawshot FAIL (see out/Y9-wsdraw-run.log)" >&2
    FAIL=$((FAIL+1))
fi

echo "Y9-regfloor: 3/3 multi-user login"
XNU_BOOT_FAST=1 sh "$HERE/Y9-boot.sh" mulogin \
    tools/xnu-boot.sh --no-build \
    --serial-expect 'login: ' \
    --serial-input tools/tests/mu-login-serial.txt \
    --secs 600 --out out/Y9-mulogin-1 > out/Y9-mulogin-run.log 2>&1 || true
if grep -a -q 'MU-SHELL-LATE-56' out/Y9-mulogin-1/serial.log 2>/dev/null; then
    echo "Y9-regfloor: mu-login PASS (out/Y9-mulogin-1)"
else
    echo "Y9-regfloor: mu-login FAIL (see out/Y9-mulogin-run.log)" >&2
    FAIL=$((FAIL+1))
fi

if [ "$FAIL" -eq 0 ]; then
    echo "Y9-regfloor: PASS (drawshot, wsdrawshot, mu-login)"
    exit 0
fi
echo "Y9-regfloor: FAILED ($FAIL boot(s))"
exit 1
