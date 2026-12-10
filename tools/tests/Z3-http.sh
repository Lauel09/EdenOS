#!/bin/bash
# Z3-http.sh -- loopback HTTP GET parity gate (backlog 3).
# Host Apple Foundation is the spec; guest runs Foundation over 127.0.0.1.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
COORD=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")/coord
N=${1:-1}; OUT=out/Z3-http-$N
cd "$ROOT" || exit 2
export SUBDIR=""
for v in RAVYN_SDKROOT SYSROOT_DIR TOOLS MACOS_VERSION_MIN; do
  val=$(env -u SUBDIR bmake -V "$v" 2>/dev/null || true); [ -n "$val" ] && export "$v=$val"
done
unset SUBDIR

echo "Z3H: host probe"
clang -Wno-deprecated-declarations -DZ3_HOST -framework Foundation -o /tmp/Z3-http-host "$HERE/Z3-http.m" 2>/dev/null
clang -o /tmp/Z3-httpd "$HERE/Z3-httpd.c" 2>/dev/null
/tmp/Z3-httpd & HPD=$!
sleep 1
/tmp/Z3-http-host > "$HERE/Z3-http-host.txt" || true
kill $HPD 2>/dev/null || true
wait $HPD 2>/dev/null || true

echo "Z3H: guest probe"
"$TOOLS/clang" --sysroot="$RAVYN_SDKROOT" -o "$SYSROOT_DIR/usr/local/bin/Z3-httpd" "$HERE/Z3-httpd.c" -lSystem 2>/dev/null || {
  echo "Z3H: guest httpd compile FAILED"; exit 2; }
"$TOOLS/clang" -Wno-deprecated-declarations --sysroot="$RAVYN_SDKROOT" -F"$SYSROOT_DIR/System/Library/Frameworks" \
  -o "$SYSROOT_DIR/usr/local/bin/Z3-http" "$HERE/Z3-http.m" -framework Foundation -lSystem 2>/dev/null || {
  echo "Z3H: guest probe compile FAILED"; exit 2; }
cat > "$HERE/Z3-http-serial.txt" <<'EOF'
mount -uw /
/usr/local/bin/Z3-httpd &
/usr/local/bin/Z3-http; echo "Z3HPROBE-$((6*7))-DONE"
EOF

free=$(df -g "$ROOT/.." | awk 'NR==2{print $4}')
while [ "${free:-0}" -lt 10 ]; do echo "Z3H: disk<10GB wait"; sleep 300; free=$(df -g "$ROOT/.." | awk 'NR==2{print $4}'); done
SLOT=""; cleanup(){ [ -z "$SLOT" ] || { rm -f "$COORD/$SLOT/owner"; rmdir "$COORD/$SLOT" 2>/dev/null || true; }; }
trap cleanup EXIT HUP INT TERM
while true; do for s in 1 2 3; do if mkdir "$COORD/bootslot.$s" 2>/dev/null; then SLOT=bootslot.$s; break 2; fi; done; echo "Z3H: wait slot"; sleep 20; done
echo "Z3H $(date +%s)" > "$COORD/$SLOT/owner"
echo "Z3H: boot in $SLOT -> $OUT"
sh tools/xnu-boot.sh --boot-args -s --fast --serial-input "$HERE/Z3-http-serial.txt" \
  --stop-on '^Z3HPROBE-42-DONE' --secs 600 --out "$OUT" > "$OUT-run.log" 2>&1
echo "Z3H: boot rc=$?"
grep -a '^Z3H_' "$OUT/serial.log" 2>/dev/null > "$HERE/Z3-http-guest.txt" || true
cleanup; SLOT=""
echo "=== host ==="; grep '^Z3H_' "$HERE/Z3-http-host.txt"
echo "=== guest ==="; cat "$HERE/Z3-http-guest.txt"
python3 - "$HERE/Z3-http-host.txt" "$HERE/Z3-http-guest.txt" <<'PY'
import sys
def load(p):
    d={}
    for l in open(p, errors='replace'):
        if l.startswith('Z3H_'):
            k,_,v=l.rstrip().partition(' '); d[k]=v
    return d
h,g=load(sys.argv[1]),load(sys.argv[2]); tp=tn=0
for k in h:
    a,b=h[k],g.get(k,'(missing)'); ok=a==b; tn+=1; tp+=ok
    print(('PASS' if ok else 'DIFF')+' '+k+('' if ok else '    host='+a+' guest='+b))
print('TOTAL %d/%d'%(tp,tn))
PY
