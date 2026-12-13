#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# NEON-build.sh -- Build CANON Phase 4D components strictly in wt/NEON using
# sysroot ../build/sysroot-NEON and MAKEOBJDIRPREFIX=../build/out/arm64-obj-NEON.
# Never edits eden-os or installs into ../build/sysroot-arm64.
set -eu
export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
SYSROOT=$BUILD/sysroot-NEON
OBJDIR=$BUILD/out/arm64-obj-NEON
BASE_SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
LANE_SDK=$OBJDIR/sdk/ravynOS-arm64.sdk
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
OUT=$ROOT/out/NEON

mkdir -p "$OUT" "$OBJDIR/tools" "$OBJDIR/sdk"
[ -d "$BASE_SDK" ] || { echo "NEON-build: SKIP no arm64 SDK at $BASE_SDK" >&2; exit 2; }
[ -d "$SYSROOT" ] || { echo "NEON-build: FAIL missing $SYSROOT" >&2; exit 1; }
[ -x "$TC/usr/bin/clang" ] || { echo "NEON-build: SKIP toolchain clang missing" >&2; exit 2; }

# APFS copy-on-write clone of the base SDK into OBJDIR so fmwk-install-hook
# never mutates the shared SDK.
if [ ! -d "$LANE_SDK" ]; then
    cp -cR "$BASE_SDK" "$LANE_SDK"
fi
# Ensure lane SDK has W8 IOSurface headers/framework from sysroot-NEON
if [ -d "$SYSROOT/System/Library/Frameworks/IOSurface.framework" ]; then
    mkdir -p "$LANE_SDK/System/Library/Frameworks"
    rm -rf "$LANE_SDK/System/Library/Frameworks/IOSurface.framework"
    cp -cR "$SYSROOT/System/Library/Frameworks/IOSurface.framework" \
           "$LANE_SDK/System/Library/Frameworks/"
fi

echo "NEON-build: compiling host-vs-guest probes against macOS SDK (arm64)"
clang -O0 -Wall -Wextra -o "$OUT/NEON-cgdisplay-probe" \
    "$ROOT/tools/tests/NEON-cgdisplay-probe.c" \
    -framework CoreGraphics -framework CoreFoundation \
    -F/System/Library/PrivateFrameworks -framework SkyLight
clang -O0 -fobjc-arc -Wall -Wextra -o "$OUT/NEON-carender-probe" \
    "$ROOT/tools/tests/NEON-carender-probe.m" \
    -framework Foundation -framework CoreGraphics -framework QuartzCore \
    -framework IOSurface

_wrapdir="$OBJDIR/tools"
printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s/usr/bin/clang" --target=aarch64-apple-darwin "$@"\n' "$TC" > "$_wrapdir/clang-arm64"
printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s/usr/bin/clang++" --target=aarch64-apple-darwin "$@"\n' "$TC" > "$_wrapdir/clang++-arm64"
chmod +x "$_wrapdir/clang-arm64" "$_wrapdir/clang++-arm64"

VARS="ROOT_SOURCE_DIR ROOT_BINARY_DIR ARCH_CONFIGS KERNEL_CONFIGS \
PROD_VERSION PROD_FAMILY DEVEL DARWIN_VERSION LLVM_VERSION_MAJOR \
LLVM_VERSION_MINOR LLVM_VERSION_PATCH LLVM_VERSION PROD_MAJOR PROD_MINOR \
PROD_PATCH DARWIN_MAJOR DARWIN_MINOR DARWIN_PATCH MACOS_VERSION_MIN \
RUNTIME_SPEC_PATH OPSYS MACHINE BuildArch CpuArch \
XNU_SOURCE_DIR KEXT_SOURCE_DIR SDK_SOURCE_DIR PLATFORM_SOURCE_DIR \
RAVYN_SDKROOT_MACOSX TARGET_TRIPLE \
TOOLCHAIN TOOLS SRCTOP OBJTOP SRCROOT OBJROOT \
MK_AUTO_OBJ MK_UNIFIED_OBJDIR HOST_AR HOST_LD"

set --
export SUBDIR=""
for v in $VARS; do
    val=$(env -u SUBDIR bmake -V "$v" 2>/dev/null || true)
    [ -n "$val" ] && set -- "$@" "$v=$val"
done
unset SUBDIR

set -- "$@" TARGET_ARCH=arm64 SYSROOT_DIR="$SYSROOT" RAVYN_SDKROOT="$LANE_SDK" \
    MAKEOBJDIRPREFIX="$OBJDIR" HOST_CC=/usr/bin/clang HOST_CXX=/usr/bin/clang++

export CC="$_wrapdir/clang-arm64" CXX="$_wrapdir/clang++-arm64"
export MAKEOBJDIRPREFIX="$OBJDIR"
export MAKESYSPATH="$ROOT/BSD/share/mk"
export SYSROOT_DIR="$SYSROOT" RAVYN_SDKROOT="$LANE_SDK" TARGET_ARCH=arm64
export HOST_CC=/usr/bin/clang HOST_CXX=/usr/bin/clang++
export CFLAGS="-Wno-incompatible-sysroot"
unset MACOSX_DEPLOYMENT_TARGET

echo "NEON-build: 1/4 bmake Frameworks/SkyLight (arm64)"
bmake -C "$ROOT/Frameworks/SkyLight" "$@" -j4 all

echo "NEON-build: 2/4 bmake Frameworks/CoreGraphics (arm64)"
bmake -C "$ROOT/Frameworks/CoreGraphics" "$@" -j4 all

echo "NEON-build: 3/4 bmake Frameworks/QuartzCore (arm64)"
bmake -C "$ROOT/Frameworks/QuartzCore" "$@" -j4 all

echo "NEON-build: 4/4 bmake CoreServices/SkyLightServer (arm64)"
bmake -C "$ROOT/CoreServices/SkyLightServer" "$@" -j4 all

echo "NEON-build: staging host-built probes into $SYSROOT/usr/local/bin"
mkdir -p "$SYSROOT/usr/local/bin"
cp -f "$OUT/NEON-cgdisplay-probe" "$SYSROOT/usr/local/bin/NEON-cgdisplay-probe"
cp -f "$OUT/NEON-carender-probe"  "$SYSROOT/usr/local/bin/NEON-carender-probe"
chmod 755 "$SYSROOT/usr/local/bin/NEON-cgdisplay-probe" \
          "$SYSROOT/usr/local/bin/NEON-carender-probe"

echo "NEON-build: verifying arm64 artifacts & shas"
for p in \
    System/Library/PrivateFrameworks/SkyLight.framework/Versions/A/SkyLight \
    System/Library/Frameworks/CoreGraphics.framework/Versions/A/CoreGraphics \
    System/Library/Frameworks/QuartzCore.framework/Versions/A/QuartzCore \
    usr/local/bin/SkyLightServer \
    usr/local/bin/NEON-cgdisplay-probe \
    usr/local/bin/NEON-carender-probe; do
    [ -e "$SYSROOT/$p" ] || { echo "NEON-build: FAIL missing $p" >&2; exit 1; }
    case "$(file -b "$SYSROOT/$p")" in
        *arm64*)
            sha=$(shasum -a 256 "$SYSROOT/$p" | awk '{print $1}')
            printf '  %s %s\n' "$p" "$sha"
            ;;
        *)
            echo "NEON-build: FAIL $p not arm64: $(file -b "$SYSROOT/$p")" >&2
            exit 1
            ;;
    esac
done
echo "NEON-build: PASS"
