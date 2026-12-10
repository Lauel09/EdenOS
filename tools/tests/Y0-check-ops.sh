#!/bin/sh
# Y0 operations gate checker.  Usage: sh tools/tests/Y0-check-ops.sh <outdir>
# Verifies close, key/main button tint, API move and resize from screendumps.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
OUT=${1:?need out dir}
log="$OUT/serial.log"
fail() { echo "Y0-check-ops: FAIL: $*" >&2; exit 1; }
[ -f "$log" ] || fail "no serial log"
grep -a -q '^Y0-OPS-DONE' "$log" || fail "app did not finish"
grep -a -q '^Y0-EXIT=0' "$log" || fail "app did not exit 0"
if grep -a -E 'signal (10|11)|SIGSEGV|SIGBUS|crashed:' "$log" | grep -q .; then
    fail "a crash occurred"
fi

python3 - "$OUT" <<'PY'
import sys, os
out = sys.argv[1]
def load(name):
    p = os.path.join(out, name)
    if not os.path.isfile(p): sys.exit("missing screendump %s" % name)
    data = open(p,'rb').read(); i=0; parts=[]
    while len(parts)<4:
        while data[i:i+1].isspace(): i+=1
        if data[i:i+1]==b'#':
            while data[i:i+1] not in (b'\n',b''): i+=1
            continue
        j=i
        while not data[j:j+1].isspace(): j+=1
        parts.append(data[i:j]); i=j
    w,h=int(parts[1]),int(parts[2]); i+=1
    px=data[i:]
    def get(x,y):
        o=(y*w+x)*3; return px[o],px[o+1],px[o+2]
    return w,h,get
def share(get,x,y,w,h,pred):
    n=0; tot=0
    for yy in range(y,y+h):
        for xx in range(x,x+w):
            n+=1
            if pred(get(xx,yy)): tot+=1
    return tot/n
green=lambda p:p[1]>170 and p[0]<90 and p[2]<90
blue =lambda p:p[2]>170 and p[0]<90 and p[1]<90
dark =lambda p:max(p)<70

bw,bh,bg=load('base.ppm')
if share(bg,130,340,80,80,green) < 0.8: sys.exit("base: A not green")
if share(bg,530,340,80,80,blue)  < 0.8: sys.exit("base: B not blue")
def sat_samples(get,cx,cy):
    vals=[]
    for y in range(cy-3,cy+4):
        for x in range(cx-3,cx+4):
            r,g,b=get(x,y); vals.append(max(r,g,b)-min(r,g,b))
    return sum(vals)/len(vals)
ainact=sat_samples(bg,115,284)   # A: inactive window
bact  =sat_samples(bg,515,284)   # B: active (key) window
print("base: inactive-button saturation %.1f, active %.1f"%(ainact,bact))
if bact < 60: sys.exit("base: active traffic light not saturated (%.1f)"%bact)
if ainact > bact-30: sys.exit("base: inactive buttons not gray (in %.1f vs act %.1f)"%(ainact,bact))

mw,mh,mg=load('moved.ppm')
if share(mg,130,550,80,80,green) < 0.8: sys.exit("moved: A not at new location")
if share(mg,130,340,80,80,dark)  < 0.8: sys.exit("moved: stale green at old location")

rw,rh,rg=load('resized.ppm')
if share(rg,850,270,40,60,blue) < 0.8: sys.exit("resized: enlarged blue area missing")
if share(rg,520,460,60,30,blue) < 0.8: sys.exit("resized: blue content not redrawn")
if share(rg,130,550,80,80,green) < 0.8: sys.exit("resized: A moved off")

cw,ch,cg=load('closed.ppm')
if share(cg,520,300,200,120,blue) > 0.05: sys.exit("closed: B pixels still present")
if share(cg,520,300,200,120,dark) < 0.8: sys.exit("closed: exposed area not repainted")
if share(cg,130,550,80,80,green) < 0.8: sys.exit("closed: A disappeared")
print("ops: green/blue/move/resize/close/active-inactive all verified")
PY
echo "Y0-check-ops: PASS"
