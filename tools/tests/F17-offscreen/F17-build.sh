#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# SPDX-License-Identifier: MPL-2.0
set -eu
export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../../.." && pwd -P)
BUILD=$(CDPATH= cd -- "$ROOT/../../build" && pwd -P)
COORD=$(CDPATH= cd -- "$ROOT/../../coord" && pwd -P)
SYSROOT=$BUILD/sysroot-F17
OBJDIR=$BUILD/out/arm64-obj-F17
BASE_SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
LANE_SDK=$OBJDIR/sdk/ravynOS-arm64.sdk
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
OUT=$ROOT/out/F17
LOCK_TIMEOUT_S=${LOCK_TIMEOUT_S:-1800}

mkdir -p "$OUT" "$OBJDIR/tools" "$OBJDIR/sdk" "$SYSROOT/usr/local/bin"
[ -d "$BASE_SDK" ] || { echo "F17-build: SKIP no arm64 SDK at $BASE_SDK" >&2; exit 2; }
[ -d "$SYSROOT" ] || { echo "F17-build: FAIL missing $SYSROOT" >&2; exit 1; }
[ -x "$TC/usr/bin/clang" ] || { echo "F17-build: SKIP toolchain clang missing" >&2; exit 2; }

lock_acquire() {
    _deadline=$(( $(date +%s) + LOCK_TIMEOUT_S ))
    until mkdir "$COORD/buildlock" 2>/dev/null; do
        if [ "$(date +%s)" -ge "$_deadline" ]; then
            echo "F17-build: buildlock busy >${LOCK_TIMEOUT_S}s" >&2
            return 1
        fi
        sleep 5
    done
    printf 'F17 %s frameworks build\n' "$$" > "$COORD/buildlock/owner"
}
lock_release() { rm -rf "$COORD/buildlock"; }
trap 'lock_release 2>/dev/null || true' EXIT INT TERM

if [ ! -d "$LANE_SDK" ]; then
    cp -cR "$BASE_SDK" "$LANE_SDK"
fi

_wrapdir="$OBJDIR/tools"
if [ ! -x "$_wrapdir/clang-arm64" ]; then
    printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s/usr/bin/clang" --target=aarch64-apple-darwin "$@"\n' "$TC" > "$_wrapdir/clang-arm64"
    printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s/usr/bin/clang++" --target=aarch64-apple-darwin "$@"\n' "$TC" > "$_wrapdir/clang++-arm64"
    chmod +x "$_wrapdir/clang-arm64" "$_wrapdir/clang++-arm64"
fi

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
    val=$(env -u SUBDIR bmake -C "$ROOT" -V "$v" 2>/dev/null || true)
    [ -n "$val" ] && set -- "$@" "$v=$val"
done
unset SUBDIR

set -- "$@" TARGET_ARCH=arm64 SYSROOT_DIR="$SYSROOT" RAVYN_SDKROOT="$LANE_SDK" \
    MAKEOBJDIRPREFIX="$OBJDIR" HOST_CC=/usr/bin/clang HOST_CXX=/usr/bin/clang++ \
    ROOT_BINARY_DIR="$BUILD" OBJROOT="$BUILD" TOOLCHAIN="$TC" TOOLS="$TC/usr/bin"

export CC="$_wrapdir/clang-arm64" CXX="$_wrapdir/clang++-arm64"
export MAKEOBJDIRPREFIX="$OBJDIR"
export MAKESYSPATH="$ROOT/BSD/share/mk"
export SYSROOT_DIR="$SYSROOT" RAVYN_SDKROOT="$LANE_SDK" TARGET_ARCH=arm64
export HOST_CC=/usr/bin/clang HOST_CXX=/usr/bin/clang++
export CFLAGS="-Wno-incompatible-sysroot"
unset MACOSX_DEPLOYMENT_TARGET

lock_acquire
echo "F17-build: lock acquired; building frameworks"
bmake -C "$ROOT/Libraries/zlib" "$@" -j4 all
for fmwk in Onyx2D CoreGraphics CoreText ImageIO; do
    echo "F17-build: bmake Frameworks/$fmwk"
    bmake -C "$ROOT/Frameworks/$fmwk" "$@" -j4 all
done

echo "F17-build: building probes (host reference + guest)"
sh "$ROOT/tools/tests/F17-offscreen/F17-probes.sh"
lock_release
trap - EXIT INT TERM

echo "F17-build: verifying artifacts"
for p in \
    System/Library/Frameworks/CoreGraphics.framework/Versions/A/CoreGraphics \
    System/Library/Frameworks/CoreText.framework/Versions/A/CoreText \
    System/Library/Frameworks/ImageIO.framework/Versions/A/ImageIO \
    System/Library/Frameworks/Onyx2D.framework/Versions/A/Onyx2D; do
    [ -e "$SYSROOT/$p" ] || { echo "F17-build: FAIL missing $p" >&2; exit 1; }
    printf '  %s %s\n' "$p" "$(shasum -a 256 "$SYSROOT/$p" | awk '{print $1}')"
done
echo "F17-build: PASS"
