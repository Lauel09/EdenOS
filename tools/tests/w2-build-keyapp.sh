#!/bin/sh
# W2: cross-build the gate-3 key probe app into the private sysroot.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
BUILD=$ROOT/../build
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
SYSROOT=$BUILD/sysroot
TMP=/private/var/folders/70/3sf2jl0x4rz019_1qqpgmfz00000gn/T/opencode

"$TOOLS/clang" -c -fobjc-exceptions -fobjc-arc -g -mmacos-version-min=10.15 \
  --sysroot=$SDK -I$ROOT/Frameworks -o "$TMP/w2-keyapp.o" \
  "$ROOT/tools/tests/w2-keyapp.m"
"$TOOLS/clang" -mmacos-version-min=10.15 --sysroot=$SDK --ld-path=$TOOLS/ld64 \
  -F$SYSROOT/System/Library/Frameworks \
  -o "$SYSROOT/usr/local/bin/w2-keyapp" "$TMP/w2-keyapp.o" \
  -framework Foundation -framework AppKit -framework CoreFoundation -lSystem
echo "W2: w2-keyapp built"
