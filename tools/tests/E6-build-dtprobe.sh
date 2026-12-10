#!/bin/sh
# Cross-build the E6 IODeviceTree census probe for the guest and stage it in
# /usr/local/bin (never an Apple path).  Mirrors D2-build-colorprobe.sh.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
BUILD=$ROOT/../build
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
SYSROOT=$BUILD/sysroot
TMP=/private/var/folders/70/3sf2jl0x4rz019_1qqpgmfz00000gn/T/opencode/E6
mkdir -p "$TMP" "$SYSROOT/usr/local/bin"

"$TOOLS/clang" -c -mmacos-version-min=10.15 --sysroot=$SDK \
    -o "$TMP/E6-dtprobe.o" "$ROOT/tools/tests/E6-dtprobe.c"
"$TOOLS/clang" -mmacos-version-min=10.15 --sysroot=$SDK --ld-path=$TOOLS/ld64 \
    -F$SYSROOT/System/Library/Frameworks \
    -o "$SYSROOT/usr/local/bin/E6-dtprobe" "$TMP/E6-dtprobe.o" \
    -framework IOKit -framework CoreFoundation -lSystem
sh "$ROOT/tools/tests/E6-dt-census.sh" >/dev/null
cp "$ROOT/tools/tests/E6-dt-census.queries" "$SYSROOT/usr/local/bin/E6-dt-census.queries"
echo "E6-build-dtprobe: staged E6-dtprobe + queries in /usr/local/bin"
