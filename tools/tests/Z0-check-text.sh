#!/bin/sh
# Z0 text-editing gate.  Usage: sh tools/tests/Z0-check-text.sh <outdir>
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
OUT=${1:?need out dir}
log="$OUT/serial.log"
[ -f "$log" ] || { echo "Z0-check-text: no serial log" >&2; exit 1; }
fail() { echo "Z0-check-text: FAIL: $*" >&2; exit 1; }

grep -a -q '^Z0-TEXT-READY' "$log" || fail "field was never ready"
keys=$(grep -a -c '^Z0-TEXT-KEY' "$log" || true)
echo "Z0-check-text: AppKit received $keys keyDown events"
val=$(grep -a '^Z0-TEXT-VALUE=' "$log" | tail -1 | tr -d '\r')
[ -n "$val" ] || fail "app never reported the field value"
echo "Z0-check-text: $val"

[ -f "$OUT/win.ppm" ] || fail "no screendump"
python3 - "$OUT/win.ppm" "$val" <<'PY'
import sys
d=open(sys.argv[1],'rb').read(); i=0; parts=[]
while len(parts)<4:
    while d[i:i+1].isspace(): i+=1
    if d[i:i+1]==b'#':
        while d[i:i+1] not in (b'\n',b''): i+=1
        continue
    j=i
    while not d[j:j+1].isspace(): j+=1
    parts.append(d[i:j]); i=j
w,h=int(parts[1]),int(parts[2]); px=d[i+1:]
def get(x,y):
    o=(y*w+x)*3; return px[o],px[o+1],px[o+2]
dark=0
for y in range(415,444):
    for x in range(362,678):
        r,g,b=get(x,y)
        if max(r,g,b)<120: dark+=1
print("Z0-check-text: field text pixels %d"%dark)
if dark<40: sys.exit("Z0-check-text: no text drawn in the field (%d px)"%dark)
PY
# The gate is satisfied when the QMP-typed characters reached the field and
# the field drew them.  If keys did not reach AppKit, record the missing link.
case "$val" in
  *[Hh]ello*) echo "Z0-check-text: PASS (QMP-typed 'hello' appears in field)" ;;
  *) echo "Z0-check-text: FAIL: typed text did not reach field ($val); input link missing" >&2
     echo "Z0-check-text: MISSING-LINK keys=$keys input=QMP->guest i8042->kernel evdev->WSInput->NSEvent->field editor" >&2
     exit 1 ;;
esac
