#!/bin/sh
# E9 stretch gate: boot an unmodified host-built AppKit app with a real
# NSButton and NSTextField in the guest, click the button through QEMU PS/2
# input and require the field to change.  Host binary is built with Apple's
# SDK and staged unchanged; no Apple bytes are committed.
#
#   sh tools/tests/E9-controls.sh [n]
# Prints PASS or a specific observed reason.  FOREGROUND (boot slot held).
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
HERE=$ROOT/tools/tests
COORD=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")/coord
N=${1:-1}
OUT=out/E9-controls-$N
WORK=out/E9-controls-work-$N
SYSROOT=${SYSROOT_DIR:-$ROOT/../build/sysroot}
cd "$ROOT" || exit 2
mkdir -p "$OUT" "$WORK"

# --- host build with Apple's SDK (same flags as D5-hostbin/build.sh APPKIT) --
SDK=$(xcrun --show-sdk-path) || exit 2
xcrun clang -arch x86_64 -isysroot "$SDK" -mmacos-version-min=10.15 -O1 -w \
    -fobjc-arc -framework AppKit -framework Foundation -lobjc \
    -o "$WORK/E9-controls" "$HERE/E9-controls.m" || {
        echo "E9-controls: host build failed" >&2; exit 2; }

mkdir -p "$SYSROOT/usr/local/bin"
cp -f "$WORK/E9-controls" "$SYSROOT/usr/local/bin/E9-controls"
chmod 755 "$SYSROOT/usr/local/bin/E9-controls"
AK="$SYSROOT/System/Library/Frameworks/AppKit.framework/Versions"
[ ! -d "$AK/A" ] || [ -e "$AK/C" ] || ln -s A "$AK/C"

# tools/tests/w2-xnu-boot.sh (W2's vendored boot script) stages the userland
# but, unlike tools/xnu-boot.sh, omits /System/Library/Colors.  A real macOS
# system has those Apple catalogs: NSColorList enumerates System/Basic/Web and
# NSButton's control colors come from System.clr.  Restore the catalogs at
# test time from the already-staged Apple files (never commit new bytes), then
# copy them to their Apple path from the guest shell before the app starts.
for clr in System Basic Web; do
    cp -f "$ROOT/SystemLibrary/Colors/$clr.clr" \
        "$SYSROOT/usr/local/bin/E9-$clr.clr"
    chmod 644 "$SYSROOT/usr/local/bin/E9-$clr.clr"
done

# Hide the compositor arrow so it cannot cover the button during a click.
BUILD=$ROOT/../build
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SDKR=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
"$TOOLS/clang" -O0 -D__ravynos__ -mmacos-version-min=10.15 --sysroot="$SDKR" \
    -F"$SYSROOT/System/Library/Frameworks" -o "$SYSROOT/usr/local/bin/E9-hide-cursor" \
    "$HERE/E9-hide-cursor.c" -framework SkyLight -framework CoreFoundation \
    -lSystem || { echo "E9-controls: cursor probe build failed" >&2; exit 2; }

{
    echo 'mount -uw /'
    echo '/sbin/mount_hfs -o update /dev/disk1s1 /'
    echo '/bin/mkdir -p /System/Library/Colors'
    echo '/bin/cat /usr/local/bin/E9-System.clr > /System/Library/Colors/System.clr'
    echo '/bin/cat /usr/local/bin/E9-Basic.clr > /System/Library/Colors/Basic.clr'
    echo '/bin/cat /usr/local/bin/E9-Web.clr > /System/Library/Colors/Web.clr'
    echo '/bin/chmod 644 /System/Library/Colors/System.clr /System/Library/Colors/Basic.clr /System/Library/Colors/Web.clr'
    echo '/bin/launchctl load /System/Library/LaunchDaemons/E9-d16ws.plist'
    echo '/bin/sleep 15'
    echo '/usr/local/bin/E9-hide-cursor'
    echo 'RV_E9_TRACE=1 /usr/local/bin/E9-controls'
    echo 'echo "E9CTL-END-$((6*7))"'
} > "$WORK/serial.txt"

SLOT=""; cleanup(){ [ -z "$SLOT" ] || { rm -f "$COORD/$SLOT/owner"; rmdir "$COORD/$SLOT" 2>/dev/null || true; }; }
trap cleanup EXIT HUP INT TERM
while :; do
    for s in 1 2 3; do
        if mkdir "$COORD/bootslot.$s" 2>/dev/null; then SLOT="bootslot.$s"; break 2; fi
    done
    echo "E9-controls: waiting for a boot slot $(date +%H:%M:%S)"; sleep 20
done
echo "E9 $(date +%s)" > "$COORD/$SLOT/owner"
echo "E9-controls: boot in $SLOT -> $OUT"

sh tools/tests/w2-xnu-boot.sh --boot-args -s --fast \
    --test-job "$HERE/E9-d16ws.plist" \
    --serial-input "$WORK/serial.txt" \
    --input-script "$HERE/E9-controls.qmp" \
    --stop-on 'E9CTL-END-42' \
    --secs 900 --out "$OUT" \
    --screendump "$OUT/before.ppm@E9CTL-READY" \
    --screendump "$OUT/after.ppm@E9CTL-EDIT=clicked" \
    > "$OUT-run.log" 2>&1
cleanup; SLOT=""

log="$OUT/serial.log"
[ -f "$log" ] || { echo "E9-controls: FAIL no serial log"; exit 1; }
tr -d '\r' < "$log" > "$OUT/controls.all.txt"
echo "E9-controls: relevant log lines:"
grep -a -E 'E9CTL|E9-(SURFACE|FLUSH|COMPOSITE)|Input event:|A0-CURSOR-POS|Unknown color catalog|unrecognized selector|unimplemented|signal |SIG|dyld:|library not loaded' \
    "$OUT/controls.all.txt" | tail -80 | tee "$OUT/controls.txt"

fail=""
check() { grep -a -q "$1" "$OUT/controls.all.txt" || fail="$fail $2"; }
check 'E9CTL:step=begin'        begin
check 'E9CTL:step=content'      content
check 'E9CTL:step=field'        field
check 'E9CTL:step=button'       button
check 'E9CTL-READY'             ready
check 'E9CTL-PRESSED'           pressed
check 'E9CTL-EDIT=clicked'      edit
[ -s "$OUT/qmp-input.log" ] && fail="$fail qmp-input"

# Compare per stage against the host reference, never by totals.  Only the
# stable stage lines are compared; catalog lists and pointers differ by OS.
stage_re='^E9CTL(:step=|-READY$|-PRESSED$|-EDIT=|-DONE$)'
grep -a -E "$stage_re" "$HERE/E9-controls.host.txt" | sort -u | while IFS= read -r s; do
    grep -a -F -q "$s" "$OUT/controls.all.txt" || {
        echo "E9-controls: FAIL host stage missing in guest: $s" >&2
        echo missing > "$OUT/.stage-miss"
    }
done
[ -f "$OUT/.stage-miss" ] && fail="$fail host-stages"
rm -f "$OUT/.stage-miss"

# Pixel proof: the text field must actually change on screen.  The cursor is
# hidden for this boot, so every differing pixel must lie in the field bezel.
/usr/bin/python3 - "$OUT/before.ppm" "$OUT/after.ppm" <<'PY'
import sys
def load(p):
    with open(p, 'rb') as f:
        assert f.readline().strip() == b'P6'
        w, h = map(int, f.readline().split())
        f.readline()
        return w, h, f.read()
w, h, a = load(sys.argv[1])
_, _, b = load(sys.argv[2])
diff = [(x, y) for y in range(h) for x in range(w)
        if a[(y*w+x)*3:(y*w+x)*3+3] != b[(y*w+x)*3:(y*w+x)*3+3]]
box = (469, 355, 669, 395)          # field bezel in framebuffer coordinates
outside = [p for p in diff if not (box[0] <= p[0] <= box[2]
                                   and box[1] <= p[1] <= box[3])]
if len(diff) < 50 or outside:
    sys.exit("E9-controls: FAIL pixels: %d changed, %d outside field"
             % (len(diff), len(outside)))
print("E9-controls: field pixels changed=%d, outside-field=%d" %
      (len(diff), len(outside)))
PY
[ $? -eq 0 ] || fail="$fail pixels"

if [ -n "$fail" ]; then
    echo "E9-controls: FAIL missing:$fail"
    exit 1
fi
echo "E9-controls: PASS (host-built button click changed the field; out=$OUT)"
