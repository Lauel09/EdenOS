#!/bin/bash
# Z3-prefs.sh -- NSUserDefaults/CFPreferences layout parity gate.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
COORD=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")/coord
N=${1:-1}; OUT=out/Z3-prefs-$N
cd "$ROOT" || exit 2
export SUBDIR=""
for v in RAVYN_SDKROOT SYSROOT_DIR TOOLS MACOS_VERSION_MIN; do
  val=$(env -u SUBDIR bmake -V "$v" 2>/dev/null || true); [ -n "$val" ] && export "$v=$val"
done
unset SUBDIR
DOM="Z3Prefs${N}${RANDOM}"
export Z3_DOMAIN="$DOM"
rm -f "$HOME/Library/Preferences/$DOM.plist"
mkdir -p /tmp/Z3prefsbin
clang -Wno-deprecated-declarations -DZ3_HOST -framework Foundation -o /tmp/Z3prefsbin/Z3-prefs "$HERE/Z3-prefs.m" 2>/dev/null
/tmp/Z3prefsbin/Z3-prefs > "$HERE/Z3-prefs-host.txt" || true
"$TOOLS/clang" -Wno-deprecated-declarations --sysroot="$RAVYN_SDKROOT" -F"$SYSROOT_DIR/System/Library/Frameworks" \
  -o "$SYSROOT_DIR/usr/local/bin/Z3-prefs" "$HERE/Z3-prefs.m" -framework Foundation -lSystem 2>/dev/null || {
  echo "Z3P: guest compile FAILED"; exit 2; }
printf 'mount -uw /\nZ3_DOMAIN=%s /usr/local/bin/Z3-prefs; echo "Z3PPROBE-$((6*7))-DONE"\n' "$DOM" > "$HERE/Z3-prefs-serial.txt"
free=$(df -g "$ROOT/.." | awk 'NR==2{print $4}')
while [ "${free:-0}" -lt 10 ]; do echo "Z3P: disk<10GB wait"; sleep 300; free=$(df -g "$ROOT/.." | awk 'NR==2{print $4}'); done
SLOT=""; cleanup(){ [ -z "$SLOT" ] || { rm -f "$COORD/$SLOT/owner"; rmdir "$COORD/$SLOT" 2>/dev/null || true; }; }
trap cleanup EXIT HUP INT TERM
while true; do for s in 1 2 3; do if mkdir "$COORD/bootslot.$s" 2>/dev/null; then SLOT=bootslot.$s; break 2; fi; done; echo "Z3P: wait slot"; sleep 20; done
echo "Z3P $(date +%s)" > "$COORD/$SLOT/owner"
echo "Z3P: boot in $SLOT -> $OUT"
sh tools/xnu-boot.sh --boot-args -s --fast --serial-input "$HERE/Z3-prefs-serial.txt" \
  --stop-on '^Z3PPROBE-42-DONE' --secs 600 --out "$OUT" > "$OUT-run.log" 2>&1
echo "Z3P: boot rc=$?"
grep -a '^Z3P_' "$OUT/serial.log" 2>/dev/null > "$HERE/Z3-prefs-guest.txt" || true
cleanup; SLOT=""
echo "=== host ==="; grep '^Z3P_' "$HERE/Z3-prefs-host.txt"
echo "=== guest ==="; cat "$HERE/Z3-prefs-guest.txt"
python3 - "$HERE/Z3-prefs-host.txt" "$HERE/Z3-prefs-guest.txt" <<'PY'
import sys
def load(p):
    d={}
    for l in open(p, errors='replace'):
        if l.startswith('Z3P_'):
            k,_,v=l.rstrip().partition(' '); d[k]=v
    return d
h,g=load(sys.argv[1]),load(sys.argv[2]); tp=tn=0
for k in h:
    a,b=h[k],g.get(k,'(missing)'); ok=a==b; tn+=1; tp+=ok
    print(('PASS' if ok else 'DIFF')+' '+k+('' if ok else '    host='+a+' guest='+b))
print('TOTAL %d/%d'%(tp,tn))
PY
