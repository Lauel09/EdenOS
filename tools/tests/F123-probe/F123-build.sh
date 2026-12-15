#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# F123 incremental JPEG probe build/install.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../../.." && pwd -P)
BUILD=/Users/ariya/eden-os/build
SYSROOT=${SYSROOT:-$BUILD/sysroot-F123}
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
OUT=${OUT:-$ROOT/out/F123}
MIN=10.15
SRC=$ROOT/tools/tests/F123-probe

mkdir -p "$OUT/host/bin" "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share"

echo "F123-incjpeg: host build + golden"
clang -O1 -I "$ROOT/tools/tests/F84-probe" -o "$OUT/host/bin/f123-incjpeg" "$SRC/F123-incjpeg.m" \
    -framework ImageIO -framework CoreGraphics -framework CoreFoundation
"$OUT/host/bin/f123-incjpeg" > "$OUT/incjpeg-host1.txt" 2>&1
"$OUT/host/bin/f123-incjpeg" > "$OUT/incjpeg-host2.txt" 2>&1
diff -q "$OUT/incjpeg-host1.txt" "$OUT/incjpeg-host2.txt"
cp "$OUT/incjpeg-host1.txt" "$OUT/incjpeg-golden.txt"
cmp "$SRC/golden/f123-incjpeg-golden.txt" "$OUT/incjpeg-golden.txt"
echo "incjpeg checks: $(wc -l < "$OUT/incjpeg-golden.txt")"

echo "F123-incjpeg: guest build"
"$TC/usr/bin/clang" --target=aarch64-apple-darwin -O1 -x objective-c -mmacos-version-min=$MIN --sysroot="$SDK" \
    -I"$ROOT/Frameworks" -I"$SDK/usr/include" -I"$ROOT/tools/tests/F84-probe" \
    -F"$SYSROOT/System/Library/Frameworks" \
    -o "$SYSROOT/usr/local/bin/f123-incjpeg" "$SRC/F123-incjpeg.m" \
    -framework ImageIO -framework CoreGraphics -framework CoreFoundation -lobjc -lSystem
chmod 755 "$SYSROOT/usr/local/bin/f123-incjpeg"
cp "$OUT/incjpeg-golden.txt" "$SYSROOT/usr/local/share/f123-incjpeg-golden.txt"
chmod 644 "$SYSROOT/usr/local/share/f123-incjpeg-golden.txt"
cp "$SRC/F123-incgate" "$SYSROOT/usr/local/bin/F123J-gate"
chmod 755 "$SYSROOT/usr/local/bin/F123J-gate"
echo "F123-incjpeg: artifacts"
cd "$SYSROOT" && shasum -a 256 usr/local/bin/f123-incjpeg usr/local/share/f123-incjpeg-golden.txt usr/local/bin/F123J-gate
echo "F123-incjpeg: PASS"
