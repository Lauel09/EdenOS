#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../../.." && pwd)
BUILD=${BUILD:-$ROOT/../build}
SYSROOT=${SYSROOT:-$BUILD/sysroot-arm64}
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SDK=${SDK:-$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk}
COORD=$ROOT/../coord
MIN=10.15
SRC=$ROOT/tools/tests/cg-render/cgprobe2.c
mkdir -p "$ROOT/out/F11/host"

if [ "${1:-all}" != guest ]; then
    /usr/bin/clang -O0 -g -DF3_HOST -mmacos-version-min=$MIN -x objective-c -o "$ROOT/out/F11/cgprobe2-host" "$SRC" \
        -framework CoreGraphics -framework CoreText -framework ImageIO \
        -framework Foundation -Wno-deprecated-declarations
    echo "F11: host cgprobe2 built"
fi

if [ "${1:-all}" = all ] || [ "${1:-all}" = guest ]; then
    _deadline=$(( $(date +%s) + 900 ))
    until mkdir "$COORD/buildlock" 2>/dev/null; do
        [ "$(date +%s)" -lt "$_deadline" ] || { echo "F11: FAIL buildlock busy >900s" >&2; exit 1; }
        sleep 2
    done
    printf 'F11 %s cgprobe2\n' "$$" > "$COORD/buildlock/owner"
    trap 'rm -rf "$COORD/buildlock"' EXIT INT TERM
    mkdir -p "$SYSROOT/usr/local/bin"
    "$TOOLS/clang" -arch arm64 -O0 -g -x objective-c -mmacos-version-min=$MIN --sysroot=$SDK \
        -F"$SYSROOT/System/Library/Frameworks" -I"$ROOT/Frameworks" \
        -o "$SYSROOT/usr/local/bin/cgprobe2" "$SRC" \
        -framework CoreGraphics -framework CoreText -framework ImageIO \
        -framework Foundation -framework CoreFoundation -lobjc -lSystem \
        -Wno-deprecated-declarations
    chmod 755 "$SYSROOT/usr/local/bin/cgprobe2"
    echo "F11: guest cgprobe2 staged"
fi
