#!/bin/bash
# E7 final gate: host KAT/fuzz differential + in-kernel KPI KAT.
# Both boots/builds run in the FOREGROUND.  Prints PASS only if both pass.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
cd "$ROOT" || exit 2

bash "$HERE/E7-build-kext.sh" > out/E7-final-kext.log 2>&1 || {
    echo "E7-final: FAIL kext component build"; tail -10 out/E7-final-kext.log; exit 1; }
echo "E7-final: kext component build PASS"

bash "$HERE/E7-kat.sh" host out/E7-final-host > out/E7-final-host.log 2>&1 || {
    echo "E7-final: FAIL host KAT"; tail -10 out/E7-final-host.log; exit 1; }
tail -1 out/E7-final-host.log

bash "$HERE/E7-kern-kat.sh" out/E7-final-kern > out/E7-final-kern.log 2>&1 || {
    echo "E7-final: FAIL in-kernel KPI KAT"; tail -10 out/E7-final-kern.log; exit 1; }
tail -1 out/E7-final-kern.log

echo "E7-final: PASS"
