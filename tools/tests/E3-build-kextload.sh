#!/bin/sh
# E3 stretch: cross-build the KextManagerLoadKextWithURL probe and stage it at
# /usr/local/bin/E3-kextload in the guest.  Apple public API only (SDK header).
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
BUILD=${E3_BUILD:-$ROOT/../build}
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
SYSROOT=$BUILD/sysroot
TMP=$(mktemp -d "${TMPDIR:-/tmp}/E3kextload.XXXXXX")
trap 'rm -rf "$TMP"' EXIT
mkdir -p "$SYSROOT/usr/local/bin"
"$TOOLS/clang" -g -O0 -D__ravynos__ -mmacos-version-min=10.15 --sysroot="$SDK" \
    -I"$SDK/usr/local/include" -o "$TMP/E3-kextload" "$ROOT/tools/tests/E3-kextload.c" \
    -F"$SYSROOT/System/Library/Frameworks" \
    -framework IOKit -framework CoreFoundation -lSystem
cp -f "$TMP/E3-kextload" "$SYSROOT/usr/local/bin/E3-kextload"
chmod 755 "$SYSROOT/usr/local/bin/E3-kextload"
echo "E3-build-kextload: staged /usr/local/bin/E3-kextload"
