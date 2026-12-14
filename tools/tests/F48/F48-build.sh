#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Build Onyx2D and CoreGraphics in this worktree with the lane sysroot.
# Scoped bmake of two frameworks; the cmake chain would rebuild Libraries
# (compiler-rt configure fails on this host).
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../../.." && pwd -P)
COORD=${COORD:-$(CDPATH= cd -- "$ROOT/../../coord" && pwd -P)}
BUILD=${BUILD:-$(CDPATH= cd -- "$ROOT/../../build" && pwd -P)}
NINJA=${NINJA:-$BUILD/ninja-arm64-F48}
SYSROOT=${SYSROOT:-$BUILD/sysroot-F48}
SDK=${SDK:-$ROOT/out/F48/sdk}
TOOLS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
JOBS=${JOBS:-4}
LOCK_TIMEOUT_S=${LOCK_TIMEOUT_S:-1800}

deadline=$(( $(date +%s) + LOCK_TIMEOUT_S ))
until mkdir "$COORD/buildlock" 2>/dev/null; do
    [ "$(date +%s)" -lt "$deadline" ] || { echo "F48-build: buildlock busy >${LOCK_TIMEOUT_S}s" >&2; exit 1; }
    sleep 5
done
printf 'F48 %s build\n' "$$" > "$COORD/buildlock/owner"
trap 'rm -rf "$COORD/buildlock"' EXIT INT TERM

for fw in Onyx2D CoreGraphics; do
    /opt/homebrew/bin/cmake -E env \
        MAKESYSPATH="$ROOT/BSD/share/mk" \
        MAKEOBJDIRPREFIX="$NINJA/bmake-obj" \
        CC="$NINJA/tools/cc" CXX="$NINJA/tools/cxx" TARGET_CLANG="$NINJA/tools/cc" \
        /opt/homebrew/bin/bmake -C "$ROOT" -j"$JOBS" TARGET_ARCH=arm64 \
        ROOT_BINARY_DIR="$BUILD" SYSROOT_DIR="$SYSROOT" RAVYN_SDKROOT="$SDK" \
        MAKEOBJDIRPREFIX="$NINJA/bmake-obj" \
        HOST_CC=/usr/bin/clang HOST_CXX=/usr/bin/clang++ \
        LLVM_VERSION_MAJOR=17 LLVM_VERSION_MINOR=0 LLVM_VERSION_PATCH=6 LLVM_VERSION=17.0.6 \
        SKIP_STAGE_DEPS=1 TOP_SUBDIR=Frameworks FMWK_SUBDIR="$fw" Frameworks
    touch "$NINJA/stamps/fw-$fw.stamp"
done
