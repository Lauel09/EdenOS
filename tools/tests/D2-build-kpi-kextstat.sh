#!/bin/sh
# D2: cross-build the kextstat-equivalent probe and stage it in /usr/local/bin.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
BUILD=${D2_BUILD:-$ROOT/../build}
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
SYSROOT=$BUILD/sysroot
# Lane A8: GATE_ARCH=arm64 builds --target=aarch64-apple-darwin against
# ravynOS-arm64.sdk and stages into sysroot-arm64; default is x86_64.
GATE_ARCH=${GATE_ARCH:-x86_64}
TARGET_FLAG=
if [ "$GATE_ARCH" = arm64 ]; then
  SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
  SYSROOT=$BUILD/sysroot-arm64
  TARGET_FLAG="--target=aarch64-apple-darwin"
fi
TMP=$(mktemp -d "${TMPDIR:-/tmp}/D2kextstat.XXXXXX")
trap 'rm -rf "$TMP"' EXIT
mkdir -p "$SYSROOT/usr/local/bin"

"$TOOLS/clang" -g -D__ravynos__ $TARGET_FLAG -mmacos-version-min=10.15 --sysroot=$SDK \
  -F$SYSROOT/System/Library/Frameworks \
  -o "$TMP/D2-kpi-kextstat" "$ROOT/tools/tests/D2-kpi-kextstat.c" \
  -framework IOKit -framework CoreFoundation -lSystem
cp -f "$TMP/D2-kpi-kextstat" "$SYSROOT/usr/local/bin/D2-kpi-kextstat"
chmod 755 "$SYSROOT/usr/local/bin/D2-kpi-kextstat"
echo "D2: kextstat probe staged at /usr/local/bin/D2-kpi-kextstat"
