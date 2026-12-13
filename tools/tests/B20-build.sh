#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
#
# Build the B20 ApplicationServices/Cocoa umbrella probe for the guest and
# stage it, its wrapper and the host golden into ../build/sysroot-B20.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BUILD=${EDEN_BUILD_DIR:-/Users/ariya/Documents/eden-os/build}
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
SYSROOT=${B20_SYSROOT:-$BUILD/sysroot-B20}
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain

[ -d "$SDK" ] || { echo "B20-build: no SDK at $SDK" >&2; exit 2; }
[ -x "$TC/usr/bin/clang" ] || { echo "B20-build: no clang in $TC" >&2; exit 2; }

mkdir -p "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share/B20"
"$TC/usr/bin/clang" --target=aarch64-apple-darwin --sysroot="$SDK" \
    -mmacos-version-min=10.15 \
    -F"$SDK/System/Library/Frameworks" \
    -F"$SDK/System/Library/Frameworks/ApplicationServices.framework/Versions/A/Frameworks" \
    -o "$SYSROOT/usr/local/bin/B20-as-cocoa-probe" "$ROOT/tools/tests/B20-as-cocoa-probe.c" \
    -framework ApplicationServices -framework Cocoa --ld-path="$TC/usr/bin/ld64"
cp -f "$ROOT/tools/tests/B20-as-cocoa-reexport.sh" "$SYSROOT/usr/local/bin/B20-as-cocoa-reexport.sh"
cp -f "$ROOT/tools/tests/B20-as-cocoa-reexport.host.txt" "$SYSROOT/usr/local/share/B20/B20-as-cocoa-reexport.host.txt"
chmod +x "$SYSROOT/usr/local/bin/B20-as-cocoa-reexport.sh"
for f in usr/local/bin/B20-as-cocoa-probe usr/local/bin/B20-as-cocoa-reexport.sh usr/local/share/B20/B20-as-cocoa-reexport.host.txt; do
    printf '%s %s\n' "$(shasum -a256 "$SYSROOT/$f" | cut -c1-12)" "$f"
done
