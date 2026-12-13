#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../../.." && pwd -P)
BUILD=${BUILD:-$(CDPATH= cd -- "$ROOT/../../build" && pwd -P)}
SYSROOT=${SYSROOT:-$BUILD/sysroot-F17}
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SDK=${SDK:-$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk}
[ -d "$SDK" ] || SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
MIN=10.15
ARCH=${ARCH:-arm64}
SRC=$ROOT/tools/tests/F17-offscreen
OUT=$ROOT/out/F17
mkdir -p "$OUT/host/bin" "$OUT/host/png" "$OUT/guest-bin" "$SYSROOT/usr/local/bin" "$SRC/golden"

PROBES="cgprobe cgprobe2 cgprobe3 ctprobe ioprobe iosurfprobe"
src_of() {
    case $1 in
        cgprobe) echo "$SRC/F17-cgprobe.c";;
        cgprobe2) echo "$SRC/F17-cgprobe2.m";;
        cgprobe3) echo "$SRC/F17-cgprobe3.m";;
        ctprobe) echo "$SRC/F17-ctprobe.m";;
        ioprobe) echo "$SRC/F17-ioprobe.m";;
        iosurfprobe) echo "$SRC/F17-iosurfprobe.c";;
    esac
}
FW=" -framework CoreGraphics -framework CoreText -framework ImageIO -framework Foundation -framework IOSurface -framework CoreFoundation"

echo "F17-probes: host builds"
for p in $PROBES; do
    s=$(src_of $p)
    clang -O0 -g -DF17_HOST -x objective-c "$s" $FW -o "$OUT/host/bin/f17-$p"
done

echo "F17-probes: host goldens"
for p in $PROBES; do
    case $p in
        cgprobe|cgprobe2|cgprobe3) "$OUT/host/bin/f17-$p" "$OUT/host/png" > "$SRC/golden/f17-$p.host.txt" 2>&1 || true;;
        *) "$OUT/host/bin/f17-$p" > "$SRC/golden/f17-$p.host.txt" 2>&1 || true;;
    esac
done

echo "F17-probes: guest builds into $SYSROOT/usr/local/bin"
for p in $PROBES; do
    s=$(src_of $p)
    "$TOOLS/clang" -arch $ARCH -O0 -g -x objective-c -mmacos-version-min=$MIN --sysroot=$SDK \
        -I"$ROOT/Frameworks" -I"$SDK/usr/include" \
        -F"$SDK/System/Library/Frameworks/CoreServices.framework/Versions/A/Frameworks" \
        -F"$SYSROOT/System/Library/Frameworks" \
        -o "$SYSROOT/usr/local/bin/f17-$p" "$s" \
        -framework CoreGraphics -framework CoreText -framework ImageIO \
        -framework Foundation -framework IOSurface -framework CoreFoundation \
        -lobjc -lSystem
    chmod 755 "$SYSROOT/usr/local/bin/f17-$p"
    cp "$SYSROOT/usr/local/bin/f17-$p" "$OUT/guest-bin/"
done
echo "F17-probes: PASS"
