#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
OUT=$ROOT/out/K4
BUILD=${ROOT_BINARY_DIR:-$ROOT/../build}
SDK=${RAVYN_SDKROOT:-$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk}
TC=${TOOLCHAIN:-$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain}
mkdir -p "$OUT/bin" "$OUT/host"
clang -arch arm64 -O1 -Wall -o "$OUT/host/K4stress" "$ROOT/tools/tests/K4-stress.c"
clang -arch arm64 -O1 -Wall -o "$OUT/host/K4pagein" "$ROOT/tools/tests/K4-pagein.c"
clang++ -arch arm64 -O1 -Wall -o "$OUT/host/K4cxx" "$ROOT/tools/tests/K4-cxx.cpp"
"$TC/usr/bin/clang" --target=aarch64-apple-darwin --sysroot="$SDK" -O1 -Wall -o "$OUT/bin/K4stress" "$ROOT/tools/tests/K4-stress.c"
"$TC/usr/bin/clang" --target=aarch64-apple-darwin --sysroot="$SDK" -O1 -Wall -o "$OUT/bin/K4pagein" "$ROOT/tools/tests/K4-pagein.c"
"$TC/usr/bin/clang++" --target=aarch64-apple-darwin --sysroot="$SDK" -O1 -Wall -o "$OUT/bin/K4cxx" "$ROOT/tools/tests/K4-cxx.cpp"
echo "K4-build: artifacts in $OUT/bin and $OUT/host"
for f in "$OUT/bin/K4stress" "$OUT/bin/K4pagein" "$OUT/bin/K4cxx" "$OUT/host/K4stress" "$OUT/host/K4pagein" "$OUT/host/K4cxx"; do
    shasum -a 256 "$f"
done
