#!/bin/sh
# Z0 controls gate.  Usage: sh tools/tests/Z0-check-controls.sh <outdir>
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
OUT=${1:?need out dir}
log="$OUT/serial.log"
[ -f "$log" ] || { echo "Z0-check-controls: no serial log" >&2; exit 1; }
fail() { echo "Z0-check-controls: FAIL: $*" >&2; exit 1; }

for m in push checkbox radio label edit slider progress; do
    grep -a -q "Z0-CTL-ADD $m " "$log" || fail "control $m was not added"
done
grep -a -q '^Z0-CTL-WIN-OK' "$log" || fail "app never displayed window"
grep -a -q '^Z0-CTL-DONE' "$log" || fail "app never finished"
grep -a -q '^Z0CT-EXIT=0' "$log" || fail "app exit != 0"
if grep -a -E 'signal (10|11)|SIGBUS|SIGSEGV|crashed:' "$log" | grep -q .; then
    fail "a crash occurred"
fi

[ -f "$OUT/win.ppm" ] || fail "no screendump"
python3 - "$OUT/win.ppm" <<'PY'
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
# PPM is top-left origin; window content (bottom-left 320,180 360x360) on a
# 1280x800 fb maps to x 320..680, y 260..620 top-left.  Each control's band:
regions={
 'push':(330,285,480,325), 'checkbox':(330,335,500,370),
 'radio':(330,372,500,405), 'label':(330,412,470,444),
 'edit':(475,412,645,444), 'slider':(330,466,585,500),
 'progress':(330,512,585,545),
}
for name,(x0,y0,x1,y1) in regions.items():
    nonwhite=0; dark=0; n=0
    for y in range(y0,y1):
        for x in range(x0,x1):
            r,g,b=get(x,y); n+=1
            if min(r,g,b)<200: nonwhite+=1
            if max(r,g,b)<120: dark+=1
    frac=nonwhite/n
    print("Z0-check-controls: %-8s nonwhite=%.3f dark=%d"%(name,frac,dark))
    if frac<0.02 and dark<20:
        sys.exit("Z0-check-controls: control %s region blank"%name)
PY
echo "Z0-check-controls: PASS"
