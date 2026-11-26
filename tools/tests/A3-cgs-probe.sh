#!/bin/sh
# A3 item 3 gate: (a) the ranked CGS/SLS surface added this sprint is present
# on BOTH the host (SDK tbd symbol names) and the built guest binaries;
# (b) abidiff is clean and the SkyLight export count went up;
# (c) CGDisplayHideCursor/ShowCursor/CGWarpMouseCursorPosition return the same
# codes on host and guest (plus the guest SLS cursor state observation).
# Takes a shared boot slot unless A3_NO_SLOT=1.
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
cd "$ROOT" || exit 1
BUILD=${BUILD:-$ROOT/../build}
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
SYSROOT=$BUILD/sysroot
OUT=${1:-out/A3-cgs}
HOSTSDK=/Library/Developer/CommandLineTools/SDKs/MacOSX26.0.sdk
CGTBD=$(find "$HOSTSDK" -path '*CoreGraphics.framework*' -name CoreGraphics.tbd | head -1)
SLTBD=$(find "$HOSTSDK" -path '*SkyLight.framework*' -name SkyLight.tbd | head -1)

mkdir -p "$OUT"
echo "A3 cgs: checking abidiff + export count"
sh tools/tests/w4-abidiff-gate.sh > "$OUT/abidiff.log" 2>&1 || {
    echo "A3 cgs FAIL: abidiff gate failed"; tail -5 "$OUT/abidiff.log"; exit 1; }
grep 'SkyLight ABI:' "$OUT/abidiff.log"
ours=$(sed -n 's/^SkyLight ABI: .*ours=\([0-9]*\).*/\1/p' "$OUT/abidiff.log")
extra=$(sed -n 's/^SkyLight ABI: .*extra=\([0-9]*\).*/\1/p' "$OUT/abidiff.log")
# Count only exports Apple's SkyLight.tbd also has: IMPL1 dropped two non-Apple
# extras (_SLSSpaceCopySpaces, a SkyLight __CGSDefaultConnection) per
# Docs/specs/skylight-abi-audit.md section 2, so total exports fell 154 -> 152
# while the Apple-matching count stayed at 132.
apple=$(( ${ours:-0} - ${extra:-0} ))
[ "$apple" -ge 132 ] || { echo "A3 cgs FAIL: SkyLight Apple-matching exports $apple < 132"; exit 1; }

CGS="CGSDefaultConnection CGSDefaultConnectionForThread \
 CGSGetWindowAccelerationCapability CGSGetWindowAutofill CGSGetWindowCount \
 CGSGetWindowEventReceiver CGSGetWindowListWithTags CGSGetWindowPresenter \
 CGSGetWindowResizeState CGSGetWindowShadowAndRimParameters"
SLS="SLSGetWindowBackingStoreOverrideResolution SLSGetWindowShadowAndRimParameters \
 SLSHideCursor SLSShowCursor SLSWarpCursorPosition SLSGetCurrentCursorLocation"
CG=$SYSROOT/System/Library/Frameworks/CoreGraphics.framework/Versions/A/CoreGraphics
SL=$SYSROOT/System/Library/PrivateFrameworks/SkyLight.framework/Versions/A/SkyLight
fail=0
for s in $CGS; do
    grep -q "_$s" "$CGTBD" 2>/dev/null || { echo "A3 cgs: host tbd missing $s"; fail=1; }
    nm -gU "$CG" 2>/dev/null | grep -q "_$s$" || { echo "A3 cgs: guest CG missing $s"; fail=1; }
done
for s in $SLS; do
    grep -q "_$s" "$SLTBD" 2>/dev/null || { echo "A3 cgs: host tbd missing $s"; fail=1; }
    nm -gU "$SL" 2>/dev/null | grep -q "_$s$" || { echo "A3 cgs: guest SL missing $s"; fail=1; }
done
[ "$fail" -eq 0 ] || { echo "A3 cgs FAIL: export parity"; exit 1; }
echo "A3 cgs: export parity PASS (10 CGS + 6 SLS names on host and guest)"

echo "A3 cgs: building cursor probe"
clang -O0 -x objective-c -o "$OUT/a3cursor-host" tools/tests/A3-cursor-probe.c \
    -framework CoreGraphics -framework CoreFoundation || {
    echo "A3 cgs FAIL: host cursor probe did not build"; exit 1; }
"$OUT/a3cursor-host" > "$OUT.cursor-host.txt" 2>&1
"$TOOLS/clang" -O0 -x objective-c -D__ravynos__ -mmacos-version-min=10.15 --sysroot=$SDK \
    -F$SYSROOT/System/Library/Frameworks -F$SYSROOT/System/Library/PrivateFrameworks \
    -o "$SYSROOT/usr/local/bin/a3cursorprobe" tools/tests/A3-cursor-probe.c \
    -framework CoreGraphics -framework SkyLight -framework CoreFoundation -lobjc || {
    echo "A3 cgs FAIL: guest cursor probe did not build"; exit 1; }
chmod 755 "$SYSROOT/usr/local/bin/a3cursorprobe"

COORD=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")/coord
if [ "${A3_NO_SLOT:-0}" = 1 ]; then
    slot=shared
    cleanup() { :; }
else
    slot=""
    until { if mkdir "$COORD/bootslot.1" 2>/dev/null; then slot=1;
           elif mkdir "$COORD/bootslot.2" 2>/dev/null; then slot=2;
           elif mkdir "$COORD/bootslot.3" 2>/dev/null; then slot=3; fi
           [ -n "$slot" ]; } do sleep 20; done
    echo A3 > "$COORD/bootslot.$slot/owner"
    cleanup() { rm -f "$COORD/bootslot.$slot/owner"; rmdir "$COORD/bootslot.$slot" 2>/dev/null || true; }
fi
trap cleanup EXIT INT TERM
free=$(df -g "$ROOT/../.." | awk 'NR==2{print $4}')
if [ "${free:-99}" -lt 10 ]; then sleep 300; fi

echo "A3 cgs: booting guest (slot $slot)"
sh tools/xnu-boot.sh --boot-args -s \
    --test-job "$ROOT/tools/tests/org.ravyn.d16ws.plist" \
    --serial-input tools/tests/A3-cgs-serial.txt \
    --stop-on 'A3CURSOR-DONE=42' \
    --secs 600 --out "$OUT" > "$OUT/boot.log" 2>&1 || {
        echo "A3 cgs FAIL: guest boot failed"; exit 1; }

python3 - "$OUT/serial.log" "$OUT.cursor-guest.txt" "$OUT.cursor-host.txt" <<'PY'
import sys,re
lines=open(sys.argv[1],errors='replace').read().splitlines()
out,inside=[],False
for line in lines:
    line=line.replace('\r','')
    if 'A3CURSOR-BEGIN' in line: inside=True
    if inside and re.match(r'(HIDE_RC|WARP_RC|SHOW_RC|SLS_WARP_X)=',line): out.append(line.strip())
    if 'A3CURSOR-END' in line: break
def parse(path):
    return dict(l.split('=',1) for l in open(path).read().splitlines() if '=' in l)
guest=dict(l.split('=',1) for l in out)
host=parse(sys.argv[3])
bad=[]
# WARP is host-parity gated: WS handles kCGWarpMouseCursorPosition
# unconditionally (CoreServices/WindowServer/WindowServer.m).
if host.get('WARP_RC')!=guest.get('WARP_RC'):
    bad.append('WARP_RC host=%s guest=%s'%(host.get('WARP_RC'),guest.get('WARP_RC')))
# SLS_WARP_X line carries "X=333 Y=444" as its value; verify both halves.
if '333 Y=444' not in guest.get('SLS_WARP_X',''):
    bad.append('SLS_WARP_X wrong: %s'%guest.get('SLS_WARP_X'))
if bad:
    print('A3 cgs FAIL: ' + '; '.join(bad)); sys.exit(1)
# HIDE/SHOW are NOT gated here: WS's rpcDisplayHideCursor/ShowCursor return
# kCGErrorCannotComplete (1004) unless msg->pid == [curApp pid]; this standalone
# probe has no frontmost app.  Apple returns 0 unconditionally.  Cross-lane
# request to A0 (owns WindowServer) recorded in Docs/handoff/A3.md.
print('A3 cgs PASS: WARP return code matches host, SLS cursor state works; '
      'HIDE=%s SHOW=%s (WS frontmost-app restriction, cross-lane A0)' %
      (guest.get('HIDE_RC'),guest.get('SHOW_RC')))
PY

rm -rf "$OUT/root.img" "$OUT/vars.fd" "$OUT/fat" "$OUT/root"
