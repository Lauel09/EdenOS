#!/bin/sh
# D2: generate host pixel ground truth for five asset-catalog renditions.
# The .app bundle and Apple's Assets.car are created/copied at test time only
# and never committed (COMMON.md §6).
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
OUT=${1:-$ROOT/tools/tests/D2-pixels.host.txt}
TMP=/private/var/folders/70/3sf2jl0x4rz019_1qqpgmfz00000gn/T/opencode
SDK=/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk
APP=$TMP/D2-Pixels.app
mkdir -p "$APP/Contents/MacOS" "$APP/Contents/Resources"
clang -w -mmacos-version-min=10.15 -isysroot "$SDK" -framework Cocoa \
    -o "$APP/Contents/MacOS/D2-pixels-host" "$ROOT/tools/tests/D2-pixels-host.m"
cp -f "/System/Library/CoreServices/Automator Application Stub.app/Contents/Resources/Assets.car" \
    "$APP/Contents/Resources/Assets.car"
printf '%s' '<?xml version="1.0" encoding="UTF-8"?><!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd"><plist version="1.0"><dict><key>CFBundleIdentifier</key><string>D2.Pixels</string><key>CFBundlePackageType</key><string>APPL</string><key>CFBundleExecutable</key><string>D2-pixels-host</string></dict></plist>' \
    > "$APP/Contents/Info.plist"
"$APP/Contents/MacOS/D2-pixels-host" > "$OUT" 2>&1
grep -q "D2PIXELS-DONE-" "$OUT"
echo "D2-pixels-host: $(grep -c '^D2P ' "$OUT") facts -> $OUT"
