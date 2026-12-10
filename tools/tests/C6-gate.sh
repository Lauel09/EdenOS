#!/bin/bash
# C6 gates 1 and 3: one foreground boot proves both
#   1) NSTemporaryDirectory == confstr(_CS_DARWIN_USER_TEMP_DIR) with an
#      Apple-shaped /var/folders/XX/<hash>/T/ path in the guest, and the
#      NSCachesDirectory path matches Apple's ~/Library/Caches contract;
#   3) five host-vs-guest Foundation parity cases on those APIs.
# Uses a shared bootslot lock and releases it before diffing.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
COORD=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")/coord
N=${1:-1}
OUT=out/C6-dir-$N
cd "$ROOT" || exit 2
mkdir -p "$OUT"

export SUBDIR=""
for v in TOOLS RAVYN_SDKROOT SYSROOT_DIR; do
    val=$(env -u SUBDIR bmake -V "$v" 2>/dev/null || true)
    [ -n "$val" ] && export "$v=$val"
done
unset SUBDIR

echo "C6: compiling host probe (Apple Foundation = spec)"
clang -framework Foundation "$HERE/C6-dirprobe.m" -o "/tmp/C6-host-$N" \
    2>"/tmp/C6-host-$N.err" || {
        echo "C6: HOST COMPILE FAILED"; head -20 "/tmp/C6-host-$N.err"; exit 2; }
"/tmp/C6-host-$N" > "/tmp/C6-host-$N.txt"

echo "C6: compiling guest probe"
"$TOOLS/clang" -mmacos-version-min=10.15 --sysroot="$RAVYN_SDKROOT" \
    -F"$SYSROOT_DIR/System/Library/Frameworks" \
    -o "$SYSROOT_DIR/usr/local/bin/C6-dirprobe" "$HERE/C6-dirprobe.m" \
    -framework Foundation -lSystem 2>"$OUT/C6-guest-compile.err" || {
        echo "C6: GUEST COMPILE FAILED"; head -30 "$OUT/C6-guest-compile.err"; exit 2; }

free=$(df -g "$ROOT/.." | awk 'NR==2{print $4}')
echo "C6: disk free=${free}GB"
while [ "${free:-0}" -lt 10 ]; do
    echo "C6: disk < 10GB, waiting 300s"; sleep 300
    free=$(df -g "$ROOT/.." | awk 'NR==2{print $4}')
done
if [ "${free:-0}" -lt 20 ]; then
    rm -rf "$ROOT"/out/C6-*/root.img "$ROOT"/out/C6-*/vars.fd \
           "$ROOT"/out/C6-*/fat "$ROOT"/out/C6-*/root
fi

SLOT=""
cleanup() {
    [ -z "$SLOT" ] || { rm -f "$COORD/$SLOT/owner"; rmdir "$COORD/$SLOT" 2>/dev/null || true; }
}
trap cleanup EXIT HUP INT TERM
until mkdir "$COORD/bootslot.1" 2>/dev/null || \
      mkdir "$COORD/bootslot.2" 2>/dev/null || \
      mkdir "$COORD/bootslot.3" 2>/dev/null; do
    echo "C6: waiting for bootslot"; sleep 20
done
for n in 1 2 3; do
    [ -d "$COORD/bootslot.$n" ] || continue
    if [ ! -f "$COORD/bootslot.$n/owner" ]; then
        SLOT="bootslot.$n"
        echo "C6 $(date +%s)" > "$COORD/$SLOT/owner"
        break
    fi
done
[ -n "$SLOT" ] || { echo "C6: FAIL: no bootslot"; exit 2; }
echo "C6: boot in $SLOT -> $OUT"

sh tools/xnu-boot.sh --boot-args -s --fast \
    --serial-input "$HERE/C6-serial.txt" \
    --stop-on 'C6PROBE-42-DONE' \
    --secs 600 --out "$OUT" > "$OUT-run.log" 2>&1
echo "C6: boot rc=$?"
grep -a '^C6PROBE-42-DONE' "$OUT/serial.log" 2>/dev/null | head -1 || true
grep -a '^C6_' "$OUT/serial.log" 2>/dev/null > "$OUT/C6-guest.txt" || true
grep -a '^C6P_' "$OUT/serial.log" 2>/dev/null >> "$OUT/C6-guest.txt" || true
grep -a '^C6_' "/tmp/C6-host-$N.txt" > "/tmp/C6-host-$N-keys.txt"
grep -a '^C6P_' "/tmp/C6-host-$N.txt" >> "/tmp/C6-host-$N-keys.txt"

cleanup; SLOT=""

python3 - "/tmp/C6-host-$N.txt" "$OUT/C6-guest.txt" <<'PY'
import re, sys
def load(p):
    d={}
    try:
        for line in open(p, encoding='utf-8', errors='replace'):
            if line.startswith(('C6_','C6P_')):
                k,_,v=line.rstrip('\n').partition(' ')
                d[k]=v
    except FileNotFoundError: pass
    return d
h,g=load(sys.argv[1]),load(sys.argv[2])
print('host  raw:', {k:v for k,v in h.items() if k.startswith('C6_')})
print('guest raw:', {k:v for k,v in g.items() if k.startswith('C6_')})
shape=r'^/var/folders/[A-Za-z0-9]{2}/[A-Za-z0-9_]{10,}/[TC]/$'
temp=g.get('C6_NSTEMPDIR','')
print('G1 guest tempdir Apple-shaped :', bool(re.match(shape,temp)), temp)
print('G1 guest tempdir == confstr T :', temp == g.get('C6_CONFSTR_T',''))
print('G1 host tempdir Apple-shaped  :', bool(re.match(shape,h.get('C6_NSTEMPDIR',''))))
print('G1 guest caches ~/Library     :', g.get('C6P_CACHES_SHAPE')=='HOME/Library/Caches')
g1=(bool(re.match(shape,temp)) and temp==g.get('C6_CONFSTR_T','')
    and bool(re.match(shape,h.get('C6_NSTEMPDIR','')))
    and g.get('C6P_CACHES_SHAPE')=='HOME/Library/Caches')
print('GATE1 (NSTemporaryDirectory/confstr):', 'PASS' if g1 else 'FAIL')
keys=['C6P_T_SHAPE','C6P_NSTEMP_SHAPE','C6P_NSTEMP_MATCH_CONFSTR',
      'C6P_CACHES_SHAPE','C6P_CACHES_MATCH_HOME']
p=0
for k in keys:
    ok=(k in h and k in g and h[k]==g[k])
    p+=ok
    print(('PASS' if ok else 'DIFF'),k,'host=',h.get(k,'(missing)'),'guest=',g.get(k,'(missing)'))
g3=(p==len(keys))
print('GATE3 (5 new parity cases): %d/%d %s' % (p,len(keys),'PASS' if g3 else 'FAIL'))
print('C6-OVERALL:', 'PASS' if (g1 and g3) else 'FAIL')
sys.exit(0 if (g1 and g3) else 1)
PY
