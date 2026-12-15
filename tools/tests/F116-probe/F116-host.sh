#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../../.." && pwd -P)
SRC=$ROOT/tools/tests/F116-probe
OUT=$ROOT/out/F116
GOLD=$SRC/golden
CC=$(xcrun --find clang)
SDK=$(xcrun --show-sdk-path)
mkdir -p "$OUT" "$GOLD"
"$CC" -arch arm64 -isysroot "$SDK" -O1 -mmacosx-version-min=11.0 \
    -Wno-deprecated-declarations -o "$OUT/F116-ca-probe" \
    "$SRC/F116-ca-probe.m" \
    -framework Foundation -framework QuartzCore -framework CoreGraphics
"$OUT/F116-ca-probe" > "$OUT/F116-ca.host.1.txt" 2>"$OUT/F116-ca.host.1.err"
"$OUT/F116-ca-probe" > "$OUT/F116-ca.host.2.txt" 2>"$OUT/F116-ca.host.2.err"
diff -u "$OUT/F116-ca.host.1.txt" "$OUT/F116-ca.host.2.txt"
awk 'NR==FNR { v[++n] = $0; next } { line = $0; for (i = 1; i <= n; i++) if (index(line, v[i]) == 1) { line = "var " line; break } print line }' \
    "$SRC/golden/F116-ca.var.txt" "$OUT/F116-ca.host.2.txt" > "$GOLD/F116-ca.host.txt"
echo "F116-host: PASS $(wc -l < "$GOLD/F116-ca.host.txt") facts $(grep -c '^var ' "$GOLD/F116-ca.host.txt") var"
