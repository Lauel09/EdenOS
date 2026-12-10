#!/bin/sh
# D2: cross-build the .icns probe and stage a host app icon as a fixture.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
BUILD=$ROOT/../build
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
SYSROOT=$BUILD/sysroot
TMP=/private/var/folders/70/3sf2jl0x4rz019_1qqpgmfz00000gn/T/opencode
mkdir -p "$TMP/D2" "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/bin/D2data"

"$TOOLS/clang" -c -fobjc-exceptions -g -D__ravynos__ -mmacos-version-min=10.15 \
  --sysroot=$SDK -I$ROOT/Frameworks -I$ROOT/Frameworks/AppKit \
  -o "$TMP/D2/icnsprobe.o" "$ROOT/tools/tests/D2-icnsprobe.m"
"$TOOLS/clang" -mmacos-version-min=10.15 --sysroot=$SDK --ld-path=$TOOLS/ld64 \
  -F$SYSROOT/System/Library/Frameworks \
  -o "$SYSROOT/usr/local/bin/D2-icnsprobe" "$TMP/D2/icnsprobe.o" \
  -framework Foundation -framework AppKit -framework CoreFoundation -lz -lSystem
cp -f "/System/Applications/Calculator.app/Contents/Resources/AppIcon.icns" \
  "$SYSROOT/usr/local/bin/D2data/AppIcon.icns"
chmod 644 "$SYSROOT/usr/local/bin/D2data/AppIcon.icns"
echo "D2: D2-icnsprobe and app icon staged"
