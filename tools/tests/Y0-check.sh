#!/bin/sh
# Y0 gate checker.  Usage: sh tools/tests/Y0-check.sh <outdir> <gate>
# gate 0: titled window appears, no crash, stable display ID matching list.
# gate 1: title-band text pixels in the screendump.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
OUT=${1:?need out dir}
GATE=${2:-0}
log="$OUT/serial.log"
[ -f "$log" ] || { echo "Y0-check: no serial log" >&2; exit 1; }

fail() { echo "Y0-check gate $GATE: FAIL: $*" >&2; exit 1; }

grep -a -q '^Y0-APPKIT-WIN-OK' "$log" || fail "window never appeared"
grep -a -q '^Y0-EXIT=0' "$log" || fail "app did not exit 0"
if grep -a -E 'signal (10|11)|SIGBUS|SIGSEGV|crashed:' "$log" | grep -q .; then
    fail "a crash occurred"
fi

main=$(grep -a '^Y0-MAIN-DISPLAY=' "$log" | tail -1 | sed 's/.*=//' | tr -d '\r')
list=$(grep -a '^Y0-DISPLAY-LIST ' "$log" | tail -1 | tr -d '\r')
[ -n "$main" ] || fail "no main display ID"
[ "$main" -ne 0 ] 2>/dev/null || fail "main display ID is zero"
echo "$list" | grep -a -q -w "$main" || fail "main display ID not in display list"
echo "Y0-check gate $GATE: display ID $main stable and in list: $list"

if [ -f "$OUT/win.ppm" ]; then
    python3 - "$OUT/win.ppm" "$GATE" <<'PY'
import sys
data=open(sys.argv[1],'rb').read(); gate=int(sys.argv[2])
i=0; parts=[]
while len(parts)<4:
    while data[i:i+1].isspace(): i+=1
    if data[i:i+1]==b'#':
        while data[i:i+1] not in (b'\n',b''): i+=1
        continue
    j=i
    while not data[j:j+1].isspace(): j+=1
    parts.append(data[i:j]); i=j
w,h=int(parts[1]),int(parts[2]); i+=1; px=data[i:]
def get(x,y):
    o=(y*w+x)*3; return px[o],px[o+1],px[o+2]
green=sum(1 for y in range(305,490) for x in range(455,745)
          if (lambda p: p[1]>180 and p[0]<80 and p[2]<80)(get(x,y)))
if green < 5000:
    sys.exit("Y0-check: green window content missing (%d px)" % green)
print("Y0-check gate %d: green content %d px" % (gate,green))
if gate >= 1:
    dark=sum(1 for y in range(268,300) for x in range(450,750)
             if (lambda p: p[0]<100 and p[1]<100 and p[2]<100)(get(x,y)))
    if dark < 100:
        sys.exit("Y0-check gate 1: no text pixels in title band (%d px)" % dark)
    print("Y0-check gate 1: title-band text %d px" % dark)
PY
else
    fail "no screendump"
fi
echo "Y0-check gate $GATE: PASS"
