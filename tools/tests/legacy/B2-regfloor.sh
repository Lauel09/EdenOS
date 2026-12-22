#!/bin/sh
# B2 regression floor: drawshot, wsdrawshot and a multi-user login boot.
# Takes/releases one shared bootslot for all three; run in the FOREGROUND.
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
cd "$ROOT" || exit 1
COORD=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")/coord
N=${1:-1}

slot=""
until { if mkdir "$COORD/bootslot.1" 2>/dev/null; then slot=1;
       elif mkdir "$COORD/bootslot.2" 2>/dev/null; then slot=2;
       elif mkdir "$COORD/bootslot.3" 2>/dev/null; then slot=3; fi
       [ -n "$slot" ]; } do sleep 20; done
printf 'B2 %s %s regfloor\n' "$$" "$(date +%s)" > "$COORD/bootslot.$slot/owner"
cleanup() { rm -f "$COORD/bootslot.$slot/owner"; rmdir "$COORD/bootslot.$slot" 2>/dev/null || true; }
trap cleanup EXIT HUP INT TERM
echo "B2-regfloor: took bootslot.$slot"

fail=0
sh tools/tests/drawshot.sh "out/B2-reg-drawshot-$N" || fail=1
sh tools/tests/wsdrawshot.sh "out/B2-reg-wsdrawshot-$N" || fail=1
OUT=out/B2-reg-mulogin-$N
if tools/xnu-boot.sh --no-build \
        --serial-expect 'login: ' \
        --serial-input tools/tests/mu-login-serial.txt \
        --stop-on 'MU-SHELL-LATE-56' \
        --secs 600 --out "$OUT" > "$OUT-run.log" 2>&1 &&
   grep -aq 'MU-SHELL-LATE-56' "$OUT/serial.log"; then
    echo "B2-regfloor: mulogin PASS ($OUT)"
else
    echo "B2-regfloor: mulogin FAIL (see $OUT-run.log)" >&2
    fail=1
fi
if [ "$fail" -ne 0 ]; then
    echo "B2-regfloor: FAIL" >&2
    exit 1
fi
echo "B2-regfloor: PASS (drawshot out/B2-reg-drawshot-$N, "
echo "  wsdrawshot out/B2-reg-wsdrawshot-$N, mulogin $OUT)"
