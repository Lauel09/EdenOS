#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Build F26-ca-probe against the macOS host SDK, run it, and record the host
# golden (tools/tests/F26-quartz/golden/F26-ca.host.txt).
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../../.." && pwd -P)
OUT=$ROOT/out/F26
GOLD=$ROOT/tools/tests/F26-quartz/golden
CC=$(xcrun --find clang)
SDK=$(xcrun --show-sdk-path)
mkdir -p "$OUT" "$GOLD"
"$CC" -arch arm64 -isysroot "$SDK" -O1 -mmacosx-version-min=11.0 \
    -Wno-deprecated-declarations -o "$OUT/F26-ca-probe" \
    "$ROOT/tools/tests/F26-quartz/F26-ca-probe.m" \
    -framework Foundation -framework QuartzCore -framework CoreGraphics
"$OUT/F26-ca-probe" > "$GOLD/F26-ca.host.txt"
echo "F26-host: PASS $(wc -l < "$GOLD/F26-ca.host.txt") facts"
