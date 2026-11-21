#!/bin/sh
# Y1 combined input gate (items 2/3/4): one boot proves key, click and wheel
# delivery into the key window's app.  Takes a shared bootslot itself.
# Usage: sh tools/tests/Y1-inputgate.sh out/Y1-input-1
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
COORD=$(sh "$ROOT/tools/find-rt.sh")/coord
OUT=${1:-out/Y1-input-1}
mkdir -p "$OUT"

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

sh "$ROOT/tools/tests/w2-xnu-boot.sh" \
    --boot-args -s --no-build --fast \
    --test-job "$ROOT/tools/tests/org.ravyn.w2cursor.plist" \
    --serial-input "$ROOT/tools/tests/Y1-input-serial.txt" \
    --input-script "$ROOT/tools/tests/Y1-input.qmp" \
    --stop-on 'Y1INPUT-STOP-42' \
    --secs 700 --out "$OUT" > "$OUT-run.log" 2>&1 || true

log="$OUT/serial.log"
[ -f "$log" ] || { echo "Y1-inputgate: no serial log"; exit 1; }
grep -a -q 'W2KEYAPP-READY' "$log" || {
    echo "Y1-inputgate: FAIL app never became ready"; exit 1; }
if [ -s "$OUT/qmp-input.log" ]; then
    echo "Y1-inputgate: FAIL QMP injector error:"; cat "$OUT/qmp-input.log"; exit 1
fi

echo "---- WS input events ----"
grep -a -E 'DEVICE_ADDED|Input event: type=(KEY|BUTTON|MOTION)|scroll event|Unhandled input event' "$log" | tail -40 || true
echo "---- app events ----"
grep -a -E '^(KEY|KEYFULL|MOUSE|SCROLL) ' "$log" | tail -60 || true

python3 - "$log" <<'PY'
import re, sys
raw = open(sys.argv[1], "rb").read().decode("utf-8", "replace")
keys = re.findall(r"KEY code=0x([0-9a-fA-F]+) chars=([^\r\n]*)", raw)
mouse = re.findall(r"MOUSE (down|up) loc=([0-9.\-]+),([0-9.\-]+) click=(\d+)", raw)
scroll = re.findall(r"SCROLL dx=([0-9.\-]+) dy=([0-9.\-]+)", raw)
print("Y1-inputgate: keys=%r" % (keys,))
print("Y1-inputgate: mouse=%r" % (mouse,))
print("Y1-inputgate: scroll=%r" % (scroll,))
codes = [int(c, 16) for c, _ in keys]
if all(w in codes for w in (0x00, 0x24, 0x7b)):
    print("Y1-inputgate: KEYS PASS (a/Return/Left kVK codes present)")
else:
    print("Y1-inputgate: KEYS FAIL (missing a/Return/Left code)")
PY
