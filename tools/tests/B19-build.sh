#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
#
# Build the B19 CoreServices umbrella probe for the guest and stage it,
# its wrapper and the host golden into ../build/sysroot-B19.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BUILD=${EDEN_BUILD_DIR:-$ROOT/../build}
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
SYSROOT=$BUILD/sysroot-B19
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain

[ -d "$SDK" ] || { echo "B19-build: no SDK at $SDK" >&2; exit 2; }
[ -x "$TC/usr/bin/clang" ] || { echo "B19-build: no clang in $TC" >&2; exit 2; }

mkdir -p "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share/B19"
"$TC/usr/bin/clang" --target=aarch64-apple-darwin --sysroot="$SDK" \
    -mmacos-version-min=10.15 \
    -F"$SDK/System/Library/Frameworks" \
    -F"$SDK/System/Library/Frameworks/CoreServices.framework/Versions/A/Frameworks" \
    -o "$SYSROOT/usr/local/bin/B19-cs-probe" "$ROOT/tools/tests/B19-cs-probe.c" \
    -framework CoreServices --ld-path="$TC/usr/bin/ld64"
cp -f "$ROOT/tools/tests/B19-cs-reexport.sh" "$SYSROOT/usr/local/bin/B19-cs-reexport.sh"
cp -f "$ROOT/tools/tests/B19-cs-reexport.host.txt" "$SYSROOT/usr/local/share/B19/B19-cs-reexport.host.txt"
chmod +x "$SYSROOT/usr/local/bin/B19-cs-reexport.sh"
for f in usr/local/bin/B19-cs-probe usr/local/bin/B19-cs-reexport.sh usr/local/share/B19/B19-cs-reexport.host.txt; do
    printf '%s %s\n' "$(shasum -a256 "$SYSROOT/$f" | cut -c1-12)" "$f"
done
