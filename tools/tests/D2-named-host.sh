#!/bin/sh
# D2: host ground truth for named-image catalog selection.  Runs the same
# D2-namedprobe source on the host from two minimal app bundles containing
# unmodified host Assets.car files (copied at test time, never committed).
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
OUT=${1:-$ROOT/tools/tests/D2-named.host.txt}
TMP=/private/var/folders/70/3sf2jl0x4rz019_1qqpgmfz00000gn/T/opencode
SDK=/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk
mkdir -p "$TMP/D2"
clang -w -mmacos-version-min=10.15 -isysroot "$SDK" -framework Cocoa \
    -o "$TMP/D2/D2-namedprobe-host" "$ROOT/tools/tests/D2-namedprobe.m"

make_app() {
  app=$1; car=$2
  mkdir -p "$TMP/$app/Contents/MacOS" "$TMP/$app/Contents/Resources"
  cp -f "$TMP/D2/D2-namedprobe-host" "$TMP/$app/Contents/MacOS/D2-namedprobe"
  cp -f "$car" "$TMP/$app/Contents/Resources/Assets.car"
  printf '%s' '<?xml version="1.0" encoding="UTF-8"?><!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd"><plist version="1.0"><dict><key>CFBundleIdentifier</key><string>D2.Named</string><key>CFBundlePackageType</key><string>APPL</string><key>CFBundleExecutable</key><string>D2-namedprobe</string></dict></plist>' \
      > "$TMP/$app/Contents/Info.plist"
}

make_app D2-NamedStub.app "/System/Library/CoreServices/Automator Application Stub.app/Contents/Resources/Assets.car"
make_app D2-NamedDot.app "/System/Library/ExtensionKit/Extensions/GameControllerMacSettings.appex/Contents/Resources/Assets.car"
{
  "$TMP/D2-NamedStub.app/Contents/MacOS/D2-namedprobe" ApplicationStub
  "$TMP/D2-NamedDot.app/Contents/MacOS/D2-namedprobe" accentDot
} > "$OUT" 2>&1
grep -q "D2NAMED-DONE-" "$OUT"
echo "D2-named-host: $(grep -c '^D2N SEL' "$OUT") selections -> $OUT"
