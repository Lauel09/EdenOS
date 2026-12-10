#!/bin/sh
# D6: cross-build the color-space facts probe and the NSCustomColorSpace
# declaration probe into the private build clone / guest sysroot.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
BUILD=$ROOT/../build
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
SYSROOT=$BUILD/sysroot
SRCKEY=/Users/ariya/Documents/ravyn-os-test/ravynos
HDR=$BUILD$SRCKEY/Frameworks/AppKit/hdr
TMP=/private/var/folders/70/3sf2jl0x4rz019_1qqpgmfz00000gn/T/opencode/D6
mkdir -p "$TMP"

# item 1: this source includes only <AppKit/NSGraphics.h>, as the SDK does.
"$TOOLS/clang" -c -fobjc-arc -g -mmacos-version-min=10.15 --sysroot=$SDK \
  -I$ROOT/Frameworks -I$HDR -o "$TMP/d6-custom.o" "$ROOT/tools/tests/D6-customspace.m"
"$TOOLS/clang" -fobjc-arc -mmacos-version-min=10.15 --sysroot=$SDK --ld-path=$TOOLS/ld64 \
  -F$SYSROOT/System/Library/Frameworks -o "$TMP/d6-custom" "$TMP/d6-custom.o" \
  -framework AppKit -framework Foundation -framework CoreFoundation -lSystem

"$TOOLS/clang" -c -fobjc-exceptions -fobjc-arc -g -mmacos-version-min=10.15 \
  --sysroot=$SDK -I$ROOT/Frameworks -I$HDR -I$ROOT/Frameworks/AppKit/NSColor.subproj \
  -o "$TMP/d6-probe.o" "$ROOT/tools/tests/D6-colorprobe.m"
"$TOOLS/clang" -fobjc-arc -mmacos-version-min=10.15 --sysroot=$SDK --ld-path=$TOOLS/ld64 \
  -F$SYSROOT/System/Library/Frameworks \
  -o "$SYSROOT/usr/local/bin/D6-colorprobe" "$TMP/d6-probe.o" \
  -framework Foundation -framework AppKit -framework CoreFoundation -lSystem

echo "D6: probes built"
