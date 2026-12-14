#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
BUILD=/Users/ariya/Documents/eden-os/build
SYSROOT=${SYSROOT:-$BUILD/sysroot-C96}
OBJ=${MAKEOBJDIRPREFIX:-$BUILD/out/arm64-obj-C96}
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
WRAP=$OBJ/tools
COORD=/Users/ariya/Documents/eden-os/coord
comp=$1; shift
mkdir -p "$WRAP" "$OBJ" "$SYSROOT"
printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s" "%s/usr/bin/clang" --target=aarch64-apple-darwin "$@"\n' "$(command -v ccache || echo /usr/bin/env)" "$TC" > "$WRAP/clang-arm64"
printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s" "%s/usr/bin/clang++" --target=aarch64-apple-darwin "$@"\n' "$(command -v ccache || echo /usr/bin/env)" "$TC" > "$WRAP/clang++-arm64"
chmod +x "$WRAP/clang-arm64" "$WRAP/clang++-arm64"
deadline=$(( $(date +%s) + 600 ))
until mkdir "$COORD/buildlock" 2>/dev/null; do
  [ "$(date +%s)" -lt "$deadline" ] || { echo "buildlock busy >600s" >&2; exit 1; }
  sleep 2
done
trap 'rm -rf "$COORD/buildlock"' EXIT INT TERM
printf 'C96 %s build %s\n' "$$" "$comp" > "$COORD/buildlock/owner"
cd "$ROOT/Libraries/Libsystem/$comp"
env -u MACOSX_DEPLOYMENT_TARGET -u SUBDIR \
  CC="$WRAP/clang-arm64" CXX="$WRAP/clang++-arm64" TARGET_CLANG="$WRAP/clang-arm64" \
  HOST_CC=/usr/bin/clang HOST_CXX=/usr/bin/clang++ \
  MAKEOBJDIRPREFIX="$OBJ" \
  bmake -m "$ROOT/BSD/share/mk" \
    TARGET_ARCH=arm64 CpuArch=aarch64 MK_AUTO_OBJ=yes \
    ROOT_SOURCE_DIR="$ROOT" ROOT_BINARY_DIR="$BUILD" \
    SYSROOT_DIR="$SYSROOT" RAVYN_SDKROOT="$SDK" \
    DEVEL="$ROOT/Developer" TOOLCHAIN="$TC" TOOLS="$TC/usr/bin" \
    LD="$TC/usr/bin/ld64" MACOS_VERSION_MIN=10.15 \
    -j2 "$@"
