#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
BUILD=/Users/ariya/Documents/eden-os/build
SYSROOT=${SYSROOT:-$BUILD/sysroot-C96}
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
OUT=${OUT:-/Users/ariya/Documents/eden-os/out/C96}
mkdir -p "$OUT" "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share/C96"
clang -arch arm64 -O2 -Wall -Wextra -Wno-deprecated-declarations \
	-o "$OUT/C96probe-host" "$HERE/C96-probe.c"
timeout 20 "$OUT/C96probe-host" > "$OUT/host-run1.txt" 2>&1
timeout 20 "$OUT/C96probe-host" > "$OUT/host-run2.txt" 2>&1
if ! cmp -s "$OUT/host-run1.txt" "$OUT/host-run2.txt"; then
	echo "C96-build-probe: host runs differ" >&2
	diff "$OUT/host-run1.txt" "$OUT/host-run2.txt" | head >&2
	exit 1
fi
cp "$OUT/host-run1.txt" "$HERE/C96-probe.host.txt"
"$TC/usr/bin/clang" --target=aarch64-apple-darwin --sysroot="$SDK" \
	-O2 -Wno-deprecated-declarations -o "$SYSROOT/usr/local/bin/C96probe" \
	"$HERE/C96-probe.c"
cp "$HERE/C96-probe.host.txt" "$SYSROOT/usr/local/share/C96/probe.host.txt"
shasum -a 256 "$SYSROOT/usr/local/bin/C96probe" "$SYSROOT/usr/local/share/C96/probe.host.txt"
