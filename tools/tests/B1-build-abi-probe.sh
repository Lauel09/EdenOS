#!/bin/sh
# B1: build B1-objc-abi.m with Apple clang against Apple's SDK; run it on the
# host for the reference output and stage the same binary into the sysroot
# for the guest run.  Only Foundation is needed (no window server).
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
SYSROOT=$ROOT/../build/sysroot
APP_SDK=${Y9_SDK:-/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk}
BIN=$ROOT/out/B1-abi-bin
mkdir -p "$BIN"
cd "$ROOT"

clang -arch x86_64 -isysroot "$APP_SDK" -mmacos-version-min=10.15 -O2 -w \
    -fobjc-arc -o "$BIN/B1-objc-abi" tools/tests/B1-objc-abi.m \
    -framework Foundation -lobjc

"$BIN/B1-objc-abi" > "$BIN/host.out" 2>&1
cp -f "$BIN/B1-objc-abi" "$SYSROOT/usr/local/bin/B1-objc-abi"
echo "B1: host reference output:"
cat "$BIN/host.out"
