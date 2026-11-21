#!/bin/sh
# Y1 gate: WSInput's evdev->kVK projection must match Apple HIToolbox Events.h.
# Compiles a probe against the REAL CoreServices/WindowServer/WSInput.h with
# the private ravyn toolchain, then checks kVK_ANSI_A / Return / LeftArrow and
# the unmapped sentinel against the host SDK.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
BUILD=$ROOT/../build
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
HOSTSDK=/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk
EVH=$HOSTSDK/System/Library/Frameworks/Carbon.framework/Frameworks/HIToolbox.framework/Headers/Events.h
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT

cat > "$T/probe.m" <<'EOF'
#import <Foundation/Foundation.h>
#include <stdio.h>
#include "CoreServices/WindowServer/WSInput.h"
int main(void) {
    printf("KVK a=%04x ret=%04x left=%04x unmapped=%04x\n",
        w2_evdev_to_kvk(0x1e), w2_evdev_to_kvk(0x1c),
        w2_evdev_to_kvk(0xcb), w2_evdev_to_kvk(0x999));
    return 0;
}
EOF

"$TOOLS/clang" -x objective-c -fobjc-arc -mmacos-version-min=10.15 --sysroot=$SDK \
  -I"$ROOT" -I"$ROOT/CoreServices/WindowServer/libinput/src" \
  -I"$ROOT/CoreServices/WindowServer/libinput/include" \
  -I"$ROOT/CoreServices/WindowServer/libxkbcommon/include" \
  -I"$ROOT/CoreServices/WindowServer/libevdev/include" \
  -I"$ROOT/Frameworks" -o "$T/probe" "$T/probe.m" 2>/dev/null

got=$("$T/probe")
echo "Y1-kvk-gate: $got"

# Host ground truth from the SDK (Apple: HIToolbox/Events.h).
h_a=$(grep -E 'kVK_ANSI_A[[:space:]]*=' "$EVH" | head -1 | sed 's/.*0x\([0-9A-Fa-f]*\).*/\1/' | tr 'A-F' 'a-f')
h_ret=$(grep -E 'kVK_Return[[:space:]]*=' "$EVH" | head -1 | sed 's/.*0x\([0-9A-Fa-f]*\).*/\1/' | tr 'A-F' 'a-f')
h_left=$(grep -E 'kVK_LeftArrow[[:space:]]*=' "$EVH" | head -1 | sed 's/.*0x\([0-9A-Fa-f]*\).*/\1/' | tr 'A-F' 'a-f')
echo "Y1-kvk-gate: host SDK a=$h_a ret=$h_ret left=$h_left"

fail=0
for pair in "a:$h_a" "ret:$h_ret" "left:$h_left"; do
    key=${pair%%:*}; want=${pair#*:}
    have=$(printf '%s\n' "$got" | sed -n "s/.*$key=\([0-9a-f]*\).*/\1/p")
    # Compare numerically so 0x0000 == 0x00.
    if [ "$((16#$have))" -ne "$((16#$want))" ] 2>/dev/null; then
        echo "Y1-kvk-gate: FAIL $key got $have want $want"; fail=1
    fi
done
printf '%s\n' "$got" | grep -q 'unmapped=ffff' || {
    echo "Y1-kvk-gate: FAIL unmapped sentinel is not ffff"; fail=1; }

[ "$fail" -eq 0 ] || exit 1
echo "Y1-kvk-gate: PASS (evdev->kVK matches HIToolbox/Events.h)"
