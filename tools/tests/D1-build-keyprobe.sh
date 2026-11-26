#!/bin/sh
# D1: cross-build tools/tests/D1-keyprobe.m into the private sysroot.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
BUILD=$ROOT/../build
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
SYSROOT=$BUILD/sysroot
TMP=/private/var/folders/70/3sf2jl0x4rz019_1qqpgmfz00000gn/T/opencode

"$TOOLS/clang" -c -fobjc-exceptions -fobjc-arc -g -mmacos-version-min=10.15 \
  --sysroot=$SDK -I$ROOT/Frameworks -o "$TMP/D1-keyprobe.o" \
  "$ROOT/tools/tests/D1-keyprobe.m"
"$TOOLS/clang" -mmacos-version-min=10.15 --sysroot=$SDK --ld-path=$TOOLS/ld64 \
  -F$SYSROOT/System/Library/Frameworks \
  -o "$SYSROOT/usr/local/bin/D1-keyprobe" "$TMP/D1-keyprobe.o" \
  -framework Foundation -framework AppKit -framework CoreFoundation -lSystem
echo "D1: D1-keyprobe built"
