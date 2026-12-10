#!/bin/sh
# D2: cross-build the named-image probe and stage two minimal app bundles
# with unmodified host Assets.car files (test-time fixtures only).
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
BUILD=$ROOT/../build
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
SYSROOT=$BUILD/sysroot
TMP=/private/var/folders/70/3sf2jl0x4rz019_1qqpgmfz00000gn/T/opencode
mkdir -p "$TMP/D2" "$SYSROOT/usr/local/bin"

"$TOOLS/clang" -c -fobjc-exceptions -g -D__ravynos__ -mmacos-version-min=10.15 \
  --sysroot=$SDK -I$ROOT/Frameworks -I$ROOT/Frameworks/AppKit \
  -o "$TMP/D2/namedprobe.o" "$ROOT/tools/tests/D2-namedprobe.m"
"$TOOLS/clang" -mmacos-version-min=10.15 --sysroot=$SDK --ld-path=$TOOLS/ld64 \
  -F$SYSROOT/System/Library/Frameworks \
  -o "$TMP/D2/D2-namedprobe" "$TMP/D2/namedprobe.o" \
  -framework Foundation -framework AppKit -framework CoreFoundation -lz -lSystem

stage_app() {
  app=$SYSROOT/usr/local/bin/$1
  mkdir -p "$app/Contents/MacOS" "$app/Contents/Resources"
  cp -f "$TMP/D2/D2-namedprobe" "$app/Contents/MacOS/D2-namedprobe"
  cp -f "$2" "$app/Contents/Resources/Assets.car"
  printf '%s' '<?xml version="1.0" encoding="UTF-8"?><!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd"><plist version="1.0"><dict><key>CFBundleIdentifier</key><string>D2.Named</string><key>CFBundlePackageType</key><string>APPL</string><key>CFBundleExecutable</key><string>D2-namedprobe</string></dict></plist>' \
      > "$app/Contents/Info.plist"
}
stage_app D2-NamedStub.app "/System/Library/CoreServices/Automator Application Stub.app/Contents/Resources/Assets.car"
stage_app D2-NamedDot.app "/System/Library/ExtensionKit/Extensions/GameControllerMacSettings.appex/Contents/Resources/Assets.car"
chmod -R 755 "$SYSROOT/usr/local/bin/D2-NamedStub.app" "$SYSROOT/usr/local/bin/D2-NamedDot.app"
echo "D2: named-image probe and app bundles staged"
