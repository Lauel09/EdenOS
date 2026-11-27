#!/bin/sh
# D1 stretch gate: a window instantiated from an unmodified host nib appears
# on the guest framebuffer.  WindowServer is up for both screendumps; the
# before/after pixel difference proves the window was composited.
# Usage: sh tools/tests/D1-gate4.sh [out/D1-gate4]
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
COORD=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")/coord
OUT=${1:-out/D1-gate4}
WORK=${OUT}.work
HOST=$WORK/host
BUILD=$ROOT/../build
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
SYSROOT=$BUILD/sysroot
SERIAL=${OUT}.serial.txt
cd "$ROOT" || exit 2
mkdir -p "$HOST" "$SYSROOT/usr/local/bin/D1win"

W=$WORK/T.app/Contents/Resources
rm -rf "$WORK/T.app" "$SYSROOT/usr/local/bin/D1win"
mkdir -p "$W" "$SYSROOT/usr/local/bin/D1win"
cp -f "/System/Applications/Music.app/Contents/Resources/Base.lproj/OrganizeLibraryOptions.nib" \
      "$W/Case.nib"
cp -R "$WORK/T.app" "$SYSROOT/usr/local/bin/D1win/"

sh tools/tests/D1-build-appkit.sh > "$HOST/appkit.log" 2>&1 || {
    echo "D1-gate4: FAIL AppKit build"; tail -20 "$HOST/appkit.log"; exit 2; }
"$TOOLS/clang" -O0 -fobjc-exceptions -mmacos-version-min=10.15 --sysroot="$SDK" \
    -I"$ROOT/Frameworks/AppKit/nib.subproj" -I"$ROOT/Frameworks" \
    -F"$SYSROOT/System/Library/Frameworks" \
    -o "$SYSROOT/usr/local/bin/D1windowprobe" tools/tests/D1-windowprobe.m \
    -framework Foundation -framework AppKit -lobjc > "$HOST/build.log" 2>&1 || {
    echo "D1-gate4: FAIL probe build"; tail -20 "$HOST/build.log"; exit 2; }
echo "D1-gate4 staged probe: $(ls -l "$SYSROOT/usr/local/bin/D1windowprobe" 2>&1)"

cat > "$SERIAL" <<'EOF'
stty -echo 2>/dev/null || true
sleep 3
mount -uw /
/sbin/mount_hfs -o update /dev/disk1s1 / 2>/dev/null || true
/bin/launchctl load /System/Library/LaunchDaemons/org.ravyn.d16ws.plist 2>/dev/null || true
/bin/sleep 15
echo D1W-BEFORE
sleep 1
/usr/local/bin/D1windowprobe /usr/local/bin/D1win/T.app; echo D1G$((6*7))E0:$?
sleep 2
echo D1G$((6*7))DONE
EOF
SLOT=
cleanup() {
    [ -n "$SLOT" ] && { rm -f "$COORD/$SLOT/owner"; rmdir "$COORD/$SLOT" 2>/dev/null; SLOT=; }
    rm -rf "$OUT/root.img" "$OUT/vars.fd" "$OUT/fat" "$OUT/root" "$OUT"/*.qcow2 2>/dev/null
    rm -rf "$SYSROOT/usr/local/bin/D1win" "$SYSROOT/usr/local/bin/D1windowprobe"
    return 0
}
trap cleanup EXIT HUP INT TERM
while [ -z "$SLOT" ]; do
    for n in 1 2 3; do
        if mkdir "$COORD/bootslot.$n" 2>/dev/null; then SLOT="bootslot.$n"; break; fi
    done
    [ -n "$SLOT" ] || sleep 20
done
printf 'D1 %s %s window\n' "$$" "$(date +%s)" > "$COORD/$SLOT/owner"
df -g "$ROOT/.." | awk 'NR==2{print "D1-gate4 free GB:", $4}'
sh tools/xnu-boot.sh --boot-args -s --fast \
    --test-job "$ROOT/tools/tests/org.ravyn.d16ws.plist" \
    --serial-input "$SERIAL" --stop-on 'D1G42DONE' --secs 900 \
    --screendump "$OUT/before.ppm@D1W-BEFORE" \
    --screendump "$OUT/after.ppm@D1WIN-READY" \
    --out "$OUT" > "${OUT}.run.log" 2>&1 || true
[ -f "$OUT/serial.log" ] || { echo "D1-gate4: FAIL no serial log"; exit 1; }
cleanup
trap - EXIT HUP INT TERM

grep -a -q 'D1WIN-READY' "$OUT/serial.log" || {
    echo "D1-gate4: FAIL window probe never signalled READY"; exit 1; }
TITLE=$(sed -n 's/^D1WIN instantiate=.* title=//p' tools/tests/D1-windowprobe.host.txt | head -1)
[ -n "$TITLE" ] || { echo "D1-gate4: FAIL no host title fixture"; exit 1; }
grep -a -q "title=$TITLE" "$OUT/serial.log" || {
    echo "D1-gate4: FAIL nib window title missing (want $TITLE)"; exit 1; }
python3 - "$OUT/before.ppm" "$OUT/after.ppm" <<'PY'
import sys
def read(p):
    d=open(p,'rb').read()
    # P6 binary PPM: magic, width, height, maxval, then RGB bytes
    parts=d.split(b'\n',3)
    magic=parts[0].strip()
    w,h=map(int,parts[1].split())
    maxv=int(parts[2])
    px=parts[3][:w*h*3]
    return w,h,px
try:
    w1,h1,a=read(sys.argv[1]); w2,h2,b=read(sys.argv[2])
except Exception as e:
    print("D1-gate4: FAIL screendump parse: %s" % e); sys.exit(1)
if (w1,h1)!=(w2,h2):
    print("D1-gate4: FAIL screendump sizes differ"); sys.exit(1)
changed=sum(1 for i in range(0,min(len(a),len(b)),3)
            if abs(a[i]-b[i])+abs(a[i+1]-b[i+1])+abs(a[i+2]-b[i+2])>30)
if changed < 200:
    print("D1-gate4: FAIL no visible window (changed pixels=%d)" % changed); sys.exit(1)
print("D1-gate4: PASS (window from host nib visible: %d pixels changed, %dx%d)" %
      (changed,w1,h1))
PY
