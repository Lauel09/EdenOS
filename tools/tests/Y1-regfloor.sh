#!/bin/sh
# Y1 regression floor (COMMON §4): drawshot, wsdrawshot and a multi-user login
# boot.  Takes one shared bootslot for all three boots.
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
COORD=$(sh "$ROOT/tools/find-rt.sh")/coord
cd "$ROOT"

slot=""
while [ -z "$slot" ]; do
    for n in 1 2 3; do
        if mkdir "$COORD/bootslot.$n" 2>/dev/null; then slot=$n; break; fi
    done
    [ -n "$slot" ] || sleep 20
done
echo "Y1 $(date +%s)" > "$COORD/bootslot.$slot/owner"
cleanup() {
    rm -f "$COORD/bootslot.$slot/owner"
    rmdir "$COORD/bootslot.$slot" 2>/dev/null || true
}
trap cleanup EXIT

rc=0
sh tools/tests/drawshot.sh out/Y1-reg-draw || rc=1
sh tools/tests/wsdrawshot.sh out/Y1-reg-wsdraw || rc=1

# Multi-user login boot (no -s): wait for getty's 'login:' prompt.
tools/xnu-boot.sh \
    --serial-expect 'login: ' \
    --serial-input tools/tests/mu-login-serial.txt \
    --stop-on 'MU-SHELL-LATE-56' \
    --secs 700 --out out/Y1-reg-mulogin > out/Y1-reg-mulogin-run.log 2>&1 || true
log=out/Y1-reg-mulogin/serial.log
if [ -f "$log" ]; then
    grep -a -q 'MU-LOGIN-OK' "$log" || { echo "Y1-regfloor: FAIL no MU-LOGIN-OK"; rc=1; }
    grep -a -q 'MU-SHELL-LATE-56' "$log" || { echo "Y1-regfloor: FAIL no MU-SHELL-LATE-56"; rc=1; }
else
    echo "Y1-regfloor: FAIL no mulogin serial log"; rc=1
fi

[ "$rc" -eq 0 ] || exit 1
echo "Y1-regfloor: PASS (drawshot, wsdrawshot, multi-user login)"
