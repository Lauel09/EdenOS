#!/bin/sh
# D2: cross-build the NSColorSpace/NSColor ground-truth probe for the guest.
# Mirrors C1-build-colorprobe.sh but defines __ravynos__ so the probe's
# guest-only declarations of the new SDK APIs are activated.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
BUILD=$ROOT/../build
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
SYSROOT=$BUILD/sysroot
SRCKEY=/Users/ariya/Documents/ravyn-os-test/ravynos
HDR=$BUILD$SRCKEY/Frameworks/AppKit/hdr
TMP=/private/var/folders/70/3sf2jl0x4rz019_1qqpgmfz00000gn/T/opencode
mkdir -p "$TMP/D2"

"$TOOLS/clang" -c -fobjc-exceptions -fobjc-arc -g -D__ravynos__ -mmacos-version-min=10.15 \
  --sysroot=$SDK -I$ROOT/Frameworks -I$HDR -I$ROOT/Frameworks/AppKit/NSColor.subproj \
  -o "$TMP/D2/colorprobe.o" "$ROOT/tools/tests/D2-colorprobe.m"
"$TOOLS/clang" -mmacos-version-min=10.15 --sysroot=$SDK --ld-path=$TOOLS/ld64 \
  -F$SYSROOT/System/Library/Frameworks \
  -o "$SYSROOT/usr/local/bin/D2-colorprobe" "$TMP/D2/colorprobe.o" \
  -framework Foundation -framework AppKit -framework CoreFoundation -lSystem
echo "D2: D2-colorprobe built"
