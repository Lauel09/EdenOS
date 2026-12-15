#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Build Onyx2D and CoreGraphics from this worktree into the F105 sysroot.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../../.." && pwd -P)
COORD=${COORD:-$(CDPATH= cd -- "$ROOT/../../coord" && pwd -P)}
BUILD=${BUILD:-$(CDPATH= cd -- "$ROOT/../../build" && pwd -P)}
NINJA=${NINJA:-$BUILD/ninja-arm64}
SYSROOT=${SYSROOT:-$BUILD/sysroot-F105}
OBJDIR=${OBJDIR:-$BUILD/out/arm64-obj-F105}
BASE_SDK=${BASE_SDK:-$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk}
SDK=${SDK:-$OBJDIR/sdk/ravynOS-arm64.sdk}
JOBS=${JOBS:-2}
LOCK_TIMEOUT_S=${LOCK_TIMEOUT_S:-1800}
FRAMEWORKS=${FRAMEWORKS:-"Onyx2D CoreGraphics"}

mkdir -p "$OBJDIR/sdk" "$OBJDIR/bmake-obj" "$ROOT/out/F105"
[ -d "$BASE_SDK" ] || { echo "F105-build: SKIP no arm64 SDK at $BASE_SDK" >&2; exit 2; }
[ -d "$SYSROOT" ] || { echo "F105-build: FAIL missing $SYSROOT" >&2; exit 1; }
[ -x "$NINJA/tools/cc" ] || { echo "F105-build: FAIL no ninja tools at $NINJA" >&2; exit 1; }
[ -d "$SDK" ] || cp -cR "$BASE_SDK" "$SDK"

deadline=$(( $(date +%s) + LOCK_TIMEOUT_S ))
until mkdir "$COORD/buildlock" 2>/dev/null; do
    [ "$(date +%s)" -lt "$deadline" ] || { echo "F105-build: buildlock busy >${LOCK_TIMEOUT_S}s" >&2; exit 1; }
    sleep 5
done
printf 'F105 %s build\n' "$$" > "$COORD/buildlock/owner"
trap 'rm -rf "$COORD/buildlock"' EXIT INT TERM

for fw in $FRAMEWORKS; do
    echo "F105-build: $fw"
    /opt/homebrew/bin/cmake -E env \
        MAKESYSPATH="$ROOT/BSD/share/mk" \
        CC="$NINJA/tools/cc" CXX="$NINJA/tools/cxx" TARGET_CLANG="$NINJA/tools/cc" \
        /opt/homebrew/bin/bmake -C "$ROOT" -j"$JOBS" TARGET_ARCH=arm64 \
        ROOT_BINARY_DIR="$BUILD" SYSROOT_DIR="$SYSROOT" RAVYN_SDKROOT="$SDK" \
        MAKEOBJDIRPREFIX="$OBJDIR/bmake-obj" \
        HOST_CC=/usr/bin/clang HOST_CXX=/usr/bin/clang++ \
        LLVM_VERSION_MAJOR=17 LLVM_VERSION_MINOR=0 LLVM_VERSION_PATCH=6 LLVM_VERSION=17.0.6 \
        SKIP_STAGE_DEPS=1 TOP_SUBDIR=Frameworks FMWK_SUBDIR="$fw" Frameworks
done

echo "F105-build: PASS"
