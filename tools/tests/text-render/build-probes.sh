#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../../.." && pwd)
BUILD=${BUILD:-$ROOT/../build}
SYSROOT=${SYSROOT:-$BUILD/sysroot-arm64}
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SDK=${SDK:-$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk}
COORD=$ROOT/../coord
MIN=10.15
SRC=$ROOT/tools/tests/text-render/textprobe.m
mkdir -p "$ROOT/out/F9/host"

/usr/bin/clang -O0 -g -DTXT_HOST -mmacos-version-min=$MIN -o "$ROOT/out/F9/textprobe-host" "$SRC" \
    -framework CoreGraphics -framework CoreText -framework ImageIO -framework Foundation \
    -Wno-deprecated-declarations
echo "F9: host textprobe built"

if [ "${1:-guest}" = guest ]; then
    _deadline=$(( $(date +%s) + 900 ))
    until mkdir "$COORD/buildlock" 2>/dev/null; do
        [ "$(date +%s)" -lt "$_deadline" ] || { echo "F9: FAIL buildlock busy >900s" >&2; exit 1; }
        sleep 2
    done
    printf 'F9 %s textprobe\n' "$$" > "$COORD/buildlock/owner"
    trap 'rm -rf "$COORD/buildlock"' EXIT INT TERM
    mkdir -p "$SYSROOT/usr/local/bin"
    "$TOOLS/clang" -arch arm64 -O0 -g -x objective-c -mmacos-version-min=$MIN --sysroot=$SDK \
        -F"$SYSROOT/System/Library/Frameworks" -I"$ROOT/Frameworks" \
        -o "$SYSROOT/usr/local/bin/textprobe" "$SRC" \
        -framework CoreGraphics -framework CoreText -framework ImageIO \
        -framework Foundation -framework CoreFoundation -lobjc -lSystem \
        -Wno-deprecated-declarations
    chmod 755 "$SYSROOT/usr/local/bin/textprobe"
    echo "F9: guest textprobe staged"
fi
