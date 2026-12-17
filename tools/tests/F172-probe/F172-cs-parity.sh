#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
ROOT=$(CDPATH= cd -- "$HERE/../../.." && pwd -P)
BUILD=${BUILD:-$(CDPATH= cd -- "$ROOT/../../build" && pwd -P)}
OUTROOT=${OUTROOT:-$(CDPATH= cd -- "$ROOT/../../out" && pwd -P)}
SYSROOT=${SYSROOT:-$BUILD/sysroot-F172}
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
OUT=$OUTROOT/F172
MODE=${1:-host}

case $MODE in
host)
    mkdir -p "$OUT"
    /usr/bin/clang -O1 -o "$OUT/F172-cs-parity-host" "$HERE/F172-cs-parity.c" \
        -framework ColorSync -framework CoreGraphics -framework CoreFoundation || exit 1
    "$OUT/F172-cs-parity-host" | tee "$HERE/golden/F172-cs-parity.host.txt"
    ;;
build)
    mkdir -p "$OUT"
    "$TOOLS/clang" -target arm64-apple-darwin -mmacosx-version-min=10.15 --sysroot="$SDK" \
        -F"$SYSROOT/System/Library/Frameworks" \
        -o "$OUT/F172-cs-parity" "$HERE/F172-cs-parity.c" \
        -framework ColorSync -framework CoreGraphics -framework CoreFoundation -lSystem || exit 1
    echo "F172: built $OUT/F172-cs-parity"
    ;;
guest)
    /usr/local/bin/F172-cs-parity
    ;;
*)
    echo "usage: $0 host|build|guest" >&2
    exit 5
    ;;
esac
