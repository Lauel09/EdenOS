#!/bin/bash
# A8-cf-gate.sh -- host-built y9hostcf (Z9's unmodified CoreFoundation-only
# binary) must run unchanged in the guest after CoreFoundation re-exports the
# NSArray/NSDictionary ObjC classes.  Usage: A8-cf-gate.sh [n]
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
COORD=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")/coord
N=${1:-1}; OUT=out/A8-cf-gate-$N
WORK=out/A8-cf-work-$N
cd "$ROOT" || exit 2
export SUBDIR=""
for v in RAVYN_SDKROOT SYSROOT_DIR TOOLS MACOS_VERSION_MIN; do
  val=$(env -u SUBDIR bmake -V "$v" 2>/dev/null || true); [ -n "$val" ] && export "$v=$val"
done
unset SUBDIR
SDK=${Y9_SDK:-/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk}
# xnu-boot.sh rm -rf's its --out dir, so keep the serial file and host
# reference outside it.
mkdir -p "$WORK"

echo "A8CF: building host y9hostcf (Apple SDK, x86_64)"
clang -arch x86_64 -isysroot "$SDK" -mmacos-version-min=10.15 -O2 -w -fobjc-arc \
  -o "$WORK/y9hostcf" "$ROOT/tools/tests/Y9-host-cf.m" \
  -framework Foundation -framework CoreFoundation -lobjc || {
    echo "A8CF: FAIL host build"; exit 2; }
"$WORK/y9hostcf" > "$WORK/host.txt" 2>&1 || true

echo "A8CF: relinking CoreFoundation with ObjC class re-exports"
sh "$HERE/A8-build-cf.sh" || { echo "A8CF: FAIL CF relink"; exit 2; }

echo "A8CF: staging unchanged host binary into sysroot"
cp -f "$WORK/y9hostcf" "$SYSROOT_DIR/usr/local/bin/y9hostcf"
chmod 755 "$SYSROOT_DIR/usr/local/bin/y9hostcf"
printf 'mount -uw /\n/usr/local/bin/y9hostcf; echo "A8CF-$((6*7))-DONE"\n' > "$WORK/serial.txt"

SLOT=""; cleanup(){ [ -z "$SLOT" ] || { rm -f "$COORD/$SLOT/owner"; rmdir "$COORD/$SLOT" 2>/dev/null || true; }; }
trap cleanup EXIT HUP INT TERM
until mkdir "$COORD/bootslot.1" 2>/dev/null || mkdir "$COORD/bootslot.2" 2>/dev/null || mkdir "$COORD/bootslot.3" 2>/dev/null; do
    echo "A8CF: wait slot"; sleep 20
done
for s in 1 2 3; do [ -f "$COORD/bootslot.$s/owner" ] || SLOT="bootslot.$s"; done
[ -n "$SLOT" ] || SLOT=bootslot.3
echo "A8CF $(date +%s)" > "$COORD/$SLOT/owner"
echo "A8CF: boot in $SLOT -> $OUT"

for attempt in 1 2; do
  sh tools/xnu-boot.sh --boot-args -s --fast --serial-input "$WORK/serial.txt" \
    --stop-on '^A8CF-42-DONE' --secs 600 --out "$OUT" > "$OUT-run.log" 2>&1
  rc=$?
  echo "A8CF: boot attempt $attempt rc=$rc"
  grep -a 'A8CF-42-DONE' "$OUT/serial.log" 2>/dev/null | head -1 && break
  echo "A8CF: retrying once"
done

grep -a '^Y9F:' "$OUT/serial.log" 2>/dev/null > "$WORK/guest.txt" || true
cleanup; SLOT=""

echo "=== host ==="; cat "$WORK/host.txt"
echo "=== guest ==="; cat "$WORK/guest.txt"
python3 - "$WORK/host.txt" "$WORK/guest.txt" <<'PY'
import sys
def load(p):
    return [l.rstrip('\n') for l in open(p, errors='replace') if l.startswith('Y9F:')]
h,g=load(sys.argv[1]),load(sys.argv[2])
print('HOST lines=%d GUEST lines=%d'%(len(h),len(g)))
ok = (h==g)
print('PASS y9hostcf runs unchanged in guest' if ok else 'DIFF y9hostcf output mismatch')
for i in range(max(len(h),len(g))):
    a=h[i] if i<len(h) else '(missing)'; b=g[i] if i<len(g) else '(missing)'
    if a!=b: print('  %d: host=%r guest=%r'%(i,a,b))
sys.exit(0 if ok else 1)
PY
exit $?
