#!/bin/sh
# D2: cross-build the Assets.car parity probe and stage the three host
# catalogs as test fixtures.  Apple files are copied at test time only and
# are never added to the repository (COMMON.md §6).
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
BUILD=$ROOT/../build
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
SYSROOT=$BUILD/sysroot
TMP=/private/var/folders/70/3sf2jl0x4rz019_1qqpgmfz00000gn/T/opencode
mkdir -p "$TMP/D2" "$SYSROOT/usr/local/bin/D2data"

"$TOOLS/clang" -c -fobjc-exceptions -g -D__ravynos__ -mmacos-version-min=10.15 \
  --sysroot=$SDK -I$ROOT/Frameworks -I$ROOT/Frameworks/AppKit \
  -o "$TMP/D2/carprobe.o" "$ROOT/tools/tests/D2-carprobe.m"
"$TOOLS/clang" -mmacos-version-min=10.15 --sysroot=$SDK --ld-path=$TOOLS/ld64 \
  -F$SYSROOT/System/Library/Frameworks \
  -o "$SYSROOT/usr/local/bin/D2-carprobe" "$TMP/D2/carprobe.o" \
  -framework Foundation -framework AppKit -framework CoreFoundation -lz -lSystem

cp -f "/System/Library/ExtensionKit/Extensions/GameControllerMacSettings.appex/Contents/Resources/Assets.car" \
  "$SYSROOT/usr/local/bin/D2data/gamecontroller.car"
cp -f "/System/Library/CoreServices/Automator Application Stub.app/Contents/Resources/Assets.car" \
  "$SYSROOT/usr/local/bin/D2data/automator.car"
cp -f "/System/Library/CoreServices/Accessibility Reader.app/Contents/Resources/Assets.car" \
  "$SYSROOT/usr/local/bin/D2data/accessibility.car"
chmod 644 "$SYSROOT"/usr/local/bin/D2data/*.car
echo "D2: D2-carprobe and catalog fixtures staged"
