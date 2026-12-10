#!/bin/bash
# Z3-keyed.sh -- host/guest NSKeyedArchiver roundtrip gate. Usage: Z3-keyed.sh [n]
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
COORD=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")/coord
N=${1:-1}; OUT=out/Z3-keyed-$N
cd "$ROOT" || exit 2
export SUBDIR=""
for v in RAVYN_SDKROOT SYSROOT_DIR TOOLS MACOS_VERSION_MIN; do
  val=$(env -u SUBDIR bmake -V "$v" 2>/dev/null || true); [ -n "$val" ] && export "$v=$val"
done
unset SUBDIR
clang -Wno-deprecated-declarations -DZ3_HOST -framework Foundation -o /tmp/Z3-keyed-host "$HERE/Z3-keyed.m" 2>/dev/null
/tmp/Z3-keyed-host > "$HERE/Z3-keyed-host.txt"
"$TOOLS/clang" -Wno-deprecated-declarations --sysroot="$RAVYN_SDKROOT" -F"$SYSROOT_DIR/System/Library/Frameworks" \
  -o "$SYSROOT_DIR/usr/local/bin/Z3-keyed" "$HERE/Z3-keyed.m" -framework Foundation -lSystem 2>/dev/null
printf 'mount -uw /\n/usr/local/bin/Z3-keyed; echo "Z3KPROBE-$((6*7))-DONE"\n' > "$HERE/Z3-keyed-serial.txt"
SLOT=""; cleanup(){ [ -z "$SLOT" ] || { rm -f "$COORD/$SLOT/owner"; rmdir "$COORD/$SLOT" 2>/dev/null || true; }; }
trap cleanup EXIT HUP INT TERM
while true; do for s in 1 2 3; do if mkdir "$COORD/bootslot.$s" 2>/dev/null; then SLOT=bootslot.$s; break 2; fi; done; echo "Z3K: wait slot"; sleep 20; done
echo "Z3K $(date +%s)" > "$COORD/$SLOT/owner"
echo "Z3K: boot in $SLOT -> $OUT"
sh tools/xnu-boot.sh --boot-args -s --fast --serial-input "$HERE/Z3-keyed-serial.txt" \
  --stop-on '^Z3KPROBE-42-DONE' --secs 600 --out "$OUT" > "$OUT-run.log" 2>&1
echo "Z3K: boot rc=$?"
grep -a '^Z3K_' "$OUT/serial.log" 2>/dev/null > "$HERE/Z3-keyed-guest.txt" || true
cleanup; SLOT=""
echo "=== host ==="; grep '^Z3K_' "$HERE/Z3-keyed-host.txt"
echo "=== guest ==="; cat "$HERE/Z3-keyed-guest.txt"
python3 - "$HERE/Z3-keyed-host.txt" "$HERE/Z3-keyed-guest.txt" <<'PY'
import sys
def load(p):
    d={}
    for l in open(p, errors='replace'):
        if l.startswith('Z3K_'):
            k,_,v=l.rstrip().partition(' '); d[k]=v
    return d
h,g=load(sys.argv[1]),load(sys.argv[2])
tp=tn=0
for k in h:
    a,b=h[k],g.get(k,'(missing)'); ok=a==b; tn+=1; tp+=ok
    print(('PASS' if ok else 'DIFF')+' '+k+('    host='+a+' guest='+b if not ok else ''))
print('TOTAL %d/%d'%(tp,tn))
PY
