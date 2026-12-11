#!/bin/sh
# A3 regression-floor helper: multi-user login boot to zsh with a shared boot
# slot.  Usage: sh tools/tests/A3-mulogin.sh [out-dir]
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
cd "$ROOT" || exit 1
OUT=${1:-out/A3-mulogin}
COORD=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")/coord
slot=""
until { if mkdir "$COORD/bootslot.1" 2>/dev/null; then slot=1;
       elif mkdir "$COORD/bootslot.2" 2>/dev/null; then slot=2;
       elif mkdir "$COORD/bootslot.3" 2>/dev/null; then slot=3; fi
       [ -n "$slot" ]; } do sleep 20; done
echo A3 > "$COORD/bootslot.$slot/owner"
cleanup() { rm -f "$COORD/bootslot.$slot/owner"; rmdir "$COORD/bootslot.$slot" 2>/dev/null || true; }
trap cleanup EXIT INT TERM

free=$(df -g "$ROOT/../.." | awk 'NR==2{print $4}')
if [ "${free:-99}" -lt 10 ]; then sleep 300; fi

if tools/xnu-boot.sh --no-build \
        --serial-expect 'login: ' \
        --serial-input tools/tests/mu-login-serial.txt \
        --stop-on 'MU-SHELL-LATE-56' \
        --secs 600 --out "$OUT" > "$OUT-run.log" 2>&1 &&
   grep -aq 'MU-SHELL-LATE-56' "$OUT/serial.log"; then
    echo "A3 mulogin: PASS ($OUT)"
else
    echo "A3 mulogin: FAIL (see $OUT-run.log)" >&2
    exit 1
fi
rm -rf "$OUT/root.img" "$OUT/vars.fd" "$OUT/fat" "$OUT/root"
