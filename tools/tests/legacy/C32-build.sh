#!/bin/sh
# C32: build the probe with the host SDK (arm64) and record the host golden.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
OUT=$ROOT/out/C32
mkdir -p "$OUT/host"
SDK=${C32_SDK:-$(xcrun --sdk macosx --show-sdk-path)}
xcrun clang -x objective-c -arch arm64 -isysroot "$SDK" -mmacosx-version-min=10.15 \
    -O1 -g -fblocks -fno-objc-arc -Wall -Wno-undeclared-selector -Wno-deprecated-declarations \
    -o "$OUT/host/C32-probe" "$ROOT/tools/tests/C32-probe.m" -lobjc
"$OUT/host/C32-probe" > "$OUT/host/C32-probe.out" 2>&1 || true
grep -a '^C32-' "$OUT/host/C32-probe.out" > "$OUT/host/C32-probe.host.txt"
echo "C32-build: host lines $(wc -l < "$OUT/host/C32-probe.host.txt")"
tail -3 "$OUT/host/C32-probe.host.txt"
