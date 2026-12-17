#!/bin/sh
# Y5: build the test logger into the private sysroot (guest has none).
set -eu
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
BUILD=$ROOT/../build
SDK=$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS.sdk
TC=$BUILD/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain
"$TC/usr/bin/clang" -O2 -std=gnu17 --sysroot="$SDK" -mmacos-version-min=10.15 \
    -o "$BUILD/sysroot/usr/bin/logger" "$HERE/Y5-logger.c" -lSystem
echo "Y5-build-logger: OK"
