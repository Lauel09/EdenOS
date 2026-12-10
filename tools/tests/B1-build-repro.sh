#!/bin/sh
# B1: build the A1 minimal Apple-vs-ravyn-toolchain Cocoa repro binaries and
# stage them into the private sysroot.  The Apple-clang builds use the host
# SDK exactly as Y9-build.sh does; the ravynsrc build uses the ravyn cross
# toolchain exactly as A1-build-demo.sh does.  Preserve copies under out/ for
# otool/nm analysis (never committed).
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
BUILD=$ROOT/../build
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
SYSROOT=$BUILD/sysroot
APP_SDK=${Y9_SDK:-/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk}
TMP=/private/var/folders/70/3sf2jl0x4rz019_1qqpgmfz00000gn/T/opencode
BIN=$ROOT/out/B1-repro-bin
mkdir -p "$BIN" "$SYSROOT/usr/local/bin"

cd "$ROOT"

echo "B1: Apple-clang ARC min4 -> A1-cocoa-min4-arc"
clang -arch x86_64 -isysroot "$APP_SDK" -mmacos-version-min=10.15 -O2 -w \
    -fobjc-arc -o "$BIN/A1-cocoa-min4-arc" tools/tests/A1-cocoa-min4.m \
    -framework AppKit -framework Foundation -lobjc

echo "B1: Apple-clang non-ARC min4 -> A1-cocoa-min4-noarc"
clang -arch x86_64 -isysroot "$APP_SDK" -mmacos-version-min=10.15 -O2 -w \
    -fno-objc-arc -o "$BIN/A1-cocoa-min4-noarc" tools/tests/A1-cocoa-min4.m \
    -framework AppKit -framework Foundation -lobjc

echo "B1: ravyn-toolchain min4 -> A1-cocoa-min4-ravynsrc"
"$TOOLS/clang" -c -fobjc-exceptions -fobjc-arc -g -mmacos-version-min=10.15 \
    --sysroot=$SDK -I$ROOT/Frameworks -o "$TMP/B1-min4.o" \
    tools/tests/A1-cocoa-min4-ravynsrc.m
"$TOOLS/clang" -mmacos-version-min=10.15 --sysroot=$SDK --ld-path=$TOOLS/ld64 \
    -F$SYSROOT/System/Library/Frameworks \
    -o "$BIN/A1-cocoa-min4-ravynsrc" "$TMP/B1-min4.o" \
    -framework Foundation -framework AppKit -lSystem

for b in A1-cocoa-min4-arc A1-cocoa-min4-noarc A1-cocoa-min4-ravynsrc; do
    cp -f "$BIN/$b" "$SYSROOT/usr/local/bin/$b"
done
echo "B1: staged min4 binaries into $SYSROOT/usr/local/bin"
ls -l "$BIN"/A1-cocoa-min4-*
