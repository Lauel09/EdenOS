#!/bin/sh
# Z0 menu-bar gate.  Usage: sh tools/tests/Z0-check-menubar.sh <outdir>
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
OUT=${1:?need out dir}
log="$OUT/serial.log"
[ -f "$log" ] || { echo "Z0-check-menubar: no serial log" >&2; exit 1; }
fail() { echo "Z0-check-menubar: FAIL: $*" >&2; exit 1; }

grep -a -q '^Z0-MENU-SET' "$log" || fail "app never set main menu"
grep -a -q '^Z0-MENU-DONE' "$log" || fail "app never finished its work"
grep -a -q '^Z0MB-EXIT=0' "$log" || fail "app exit != 0"
if grep -a -E 'signal (10|11)|SIGBUS|SIGSEGV|crashed:' "$log" | grep -q .; then
    fail "a crash occurred"
fi

# WindowServer must have received the compact title list with our titles.
mb=$(grep -a 'Z0-MENUBAR:' "$log" | tail -1 || true)
[ -n "$mb" ] || fail "no Z0-MENUBAR marker from WindowServer"
for t in Z0-menubar File Edit View; do
    grep -a -q "$t" "$log" || fail "menu title $t missing from WS marker log"
done
echo "Z0-check-menubar: WS received menu-bar titles"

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
band=range(0,24)
light=dark=0
cols=set()
for y in band:
    for x in range(w):
        r,g,b=get(x,y)
        if min(r,g,b)>180: light+=1
        if max(r,g,b)<110:
            dark+=1; cols.add(x)
tot=24*w
frac=light/tot
print("Z0-check-menubar: bar light fraction %.3f, dark text px %d"%(frac,dark))
if frac<0.70: sys.exit("Z0-check-menubar: menu-bar background not drawn (%.3f)"%frac)
if dark<120: sys.exit("Z0-check-menubar: no menu-bar text pixels (%d)"%dark)
# group dark columns into runs (merge gaps <= 3 columns from antialiasing)
cs=sorted(cols); runs=[]
for c in cs:
    if not runs or c-runs[-1][1]>3: runs.append([c,c])
    else: runs[-1][1]=c
print("Z0-check-menubar: %d text runs at %s"%(len(runs),[(a,b) for a,b in runs][:10]))
if len(runs)<4: sys.exit("Z0-check-menubar: expected >=4 title runs, got %d"%len(runs))
PY
echo "Z0-check-menubar: PASS"
