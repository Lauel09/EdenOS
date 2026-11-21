#!/bin/sh
# Y0: cross-build the window-operations gate app into the private sysroot.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
BUILD=$ROOT/../build
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
SYSROOT=$BUILD/sysroot
TMP=/private/var/folders/70/3sf2jl0x4rz019_1qqpgmfz00000gn/T/opencode

"$TOOLS/clang" -c -fobjc-exceptions -fobjc-arc -g -mmacos-version-min=10.15 \
  --sysroot=$SDK -I$ROOT/Frameworks -o "$TMP/Y0-ops.o" \
  "$ROOT/tools/tests/Y0-ops.m"
"$TOOLS/clang" -mmacos-version-min=10.15 --sysroot=$SDK --ld-path=$TOOLS/ld64 \
  -F$SYSROOT/System/Library/Frameworks \
  -o "$SYSROOT/usr/local/bin/Y0-ops" "$TMP/Y0-ops.o" \
  -framework Foundation -framework AppKit -framework CoreGraphics \
  -framework CoreFoundation -lSystem
echo "Y0: Y0-ops built"
