#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Build F21-ca-probe against the macOS host SDK, run it, and record the host
# golden (tools/tests/F21-quartz/golden/F21-ca.host.txt + rendered PNGs).
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../../.." && pwd -P)
OUT=$ROOT/out/F21
GOLD=$ROOT/tools/tests/F21-quartz/golden
CC=$(xcrun --find clang)
SDK=$(xcrun --show-sdk-path)
mkdir -p "$OUT/png-host" "$GOLD"
"$CC" -arch arm64 -isysroot "$SDK" -O1 -mmacosx-version-min=11.0 \
    -Wno-deprecated-declarations -o "$OUT/F21-ca-probe" \
    "$ROOT/tools/tests/F21-quartz/F21-ca-probe.m" \
    -framework Foundation -framework QuartzCore -framework CoreGraphics \
    -framework ImageIO
"$OUT/F21-ca-probe" "$OUT/png-host" > "$GOLD/F21-ca.host.txt"
cp "$OUT/png-host"/*.png "$GOLD"/ 2>/dev/null || true
echo "F21-host: PASS $(wc -l < "$GOLD/F21-ca.host.txt") facts"
