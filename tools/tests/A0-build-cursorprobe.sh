#!/bin/sh
# A0: cross-build the CoreGraphics cursor probe into the private sysroot.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
BUILD=${BUILD:-$ROOT/../build}
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
SYSROOT=$BUILD/sysroot
TMP=/private/var/folders/70/3sf2jl0x4rz019_1qqpgmfz00000gn/T/opencode

"$TOOLS/clang" -c -fobjc-exceptions -fobjc-arc -g -mmacos-version-min=10.15 \
  --sysroot=$SDK -I$ROOT/Frameworks -o "$TMP/A0-cursorprobe.o" \
  "$ROOT/tools/tests/A0-cursorprobe.m"
"$TOOLS/clang" -mmacos-version-min=10.15 --sysroot=$SDK --ld-path=$TOOLS/ld64 \
  -F$SYSROOT/System/Library/Frameworks \
  -o "$SYSROOT/usr/local/bin/A0-cursorprobe" "$TMP/A0-cursorprobe.o" \
  -framework Foundation -framework AppKit -framework CoreGraphics \
  -framework CoreFoundation -lSystem
echo "A0: A0-cursorprobe built"
