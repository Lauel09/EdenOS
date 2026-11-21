#!/bin/sh
# X1 regression floor: multi-user login boot.  launchd starts getty on
# /dev/console; wait for 'login: ', type root + the mu-login idioms, and assert
# the shell session stays alive past the launchd bootstrapper.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
COORD=$(CDPATH= cd -- "$ROOT/../../.." && pwd)/coord
OUT=${1:-out/X1-mulogin}
cd "$ROOT" || exit 1
mkdir -p "$OUT"

SLOT=
release() {
    if [ -n "$SLOT" ]; then
        rm -f "$COORD/$SLOT/owner" 2>/dev/null || true
        rmdir "$COORD/$SLOT" 2>/dev/null || true
        SLOT=
    fi
}
trap release EXIT HUP INT TERM
while :; do
    if mkdir "$COORD/bootslot.1" 2>/dev/null; then SLOT=bootslot.1; break; fi
    if mkdir "$COORD/bootslot.2" 2>/dev/null; then SLOT=bootslot.2; break; fi
    sleep 20
done
printf 'X1 %s %s mulogin\n' "$$" "$(date +%s)" > "$COORD/$SLOT/owner"

tools/xnu-boot.sh --serial-input tools/tests/mu-login-serial.txt \
    --serial-expect 'login: ' --secs 600 --out "$OUT" \
    > "$OUT-run.log" 2>&1 || true
release
trap - EXIT HUP INT TERM

log="$OUT/serial.log"
[ -f "$log" ] || { echo "X1-mulogin: no serial log" >&2; exit 1; }
grep -a -q 'MU-LOGIN-OK' "$log" || {
    echo "X1-mulogin: MU-LOGIN-OK missing" >&2; exit 1; }
grep -a -q 'RVLOG-OK' "$log" || {
    echo "X1-mulogin: RVLOG-OK missing" >&2; exit 1; }
grep -a -q 'MU-SHELL-LATE' "$log" || {
    echo "X1-mulogin: late shell marker missing" >&2; exit 1; }
echo "X1-mulogin: PASS (multi-user login + late shell marker); out $OUT"
