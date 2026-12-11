#!/bin/sh
# E3 step 4: cross-build Apple's published kextstat_main.c from
# Kernel/kext_tools, with a small ravyn glue for the three util functions it
# calls.  The real tool (not the D2 probe) is staged at /usr/local/bin in the
# guest; no Apple path is touched.  No reverse engineering, no SDK edits.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
BUILD=${E3_BUILD:-$ROOT/../build}
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
SYSROOT=$BUILD/sysroot
# Lane A8: GATE_ARCH=arm64 stages the arm64 tool into sysroot-arm64 against
# ravynOS-arm64.sdk (the macbuild.sh --target-arch arm64 recipe); the
# default (unset/x86_64) is the original x86_64 staging, unchanged.
GATE_ARCH=${GATE_ARCH:-x86_64}
TARGET_FLAG=
if [ "$GATE_ARCH" = arm64 ]; then
  SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
  SYSROOT=$BUILD/sysroot-arm64
  TARGET_FLAG="--target=aarch64-apple-darwin"
fi
TMP=$(mktemp -d "${TMPDIR:-/tmp}/E3kextstat.XXXXXX")
trap 'rm -rf "$TMP"' EXIT
mkdir -p "$SYSROOT/usr/local/bin"

CFLAGS="-g -O0 -D__ravynos__ $TARGET_FLAG -mmacos-version-min=10.15 --sysroot=$SDK
        -I$ROOT/tools/tests/E3-kextstat-shim -I$SDK/usr/local/include
        -I$ROOT/Kernel/kext_tools"
# shellcheck disable=SC2086
"$TOOLS/clang" $CFLAGS -c "$ROOT/Kernel/kext_tools/kextstat_main.c" -o "$TMP/main.o"
# shellcheck disable=SC2086
"$TOOLS/clang" $CFLAGS -c "$ROOT/tools/tests/E3-kextstat-util.c" -o "$TMP/glue.o"
"$TOOLS/clang" $TARGET_FLAG -mmacos-version-min=10.15 --sysroot="$SDK" \
    -F"$SYSROOT/System/Library/Frameworks" \
    -o "$TMP/E3-kextstat" "$TMP/main.o" "$TMP/glue.o" \
    -framework IOKit -framework CoreFoundation -lSystem
cp -f "$TMP/E3-kextstat" "$SYSROOT/usr/local/bin/E3-kextstat"
chmod 755 "$SYSROOT/usr/local/bin/E3-kextstat"
echo "E3-build-kextstat: staged /usr/local/bin/E3-kextstat ($(shasum -a 256 "$SYSROOT/usr/local/bin/E3-kextstat" | cut -c1-16))"
