#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Build and stage named frameworks into the F116 sysroot.
# Usage: F116-build.sh Framework [Framework ...]
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../../.." && pwd -P)
BASE=$(CDPATH= cd -- "$ROOT/../.." && pwd -P)
if [ ! -d "$BASE/build/sysroot-arm64" ]; then BASE=$(CDPATH= cd -- "$ROOT/.." && pwd -P); fi
BUILD=$BASE/build
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
SYSROOT=${F116_SYSROOT:-$BUILD/sysroot-F116}
OBJROOT=${F116_OBJROOT:-$BUILD/out/arm64-obj-F116}
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
COORD=$BASE/coord
JOBS=${JOBS:-4}
FW_LIST=$*
cd "$ROOT" || exit 1

[ -n "$FW_LIST" ] || { echo "F116-build: usage: F116-build.sh Framework [...]" >&2; exit 2; }
[ -d "$SDK" ] || { echo "F116-build: SKIP no arm64 SDK at $SDK" >&2; exit 2; }
[ -x "$TC/usr/bin/clang" ] || { echo "F116-build: SKIP toolchain clang missing" >&2; exit 2; }
[ -d "$SYSROOT" ] || { echo "F116-build: SKIP no sysroot $SYSROOT" >&2; exit 2; }

mkdir -p "$OBJROOT/tools" "$OBJROOT/sdk"
if [ ! -d "$OBJROOT/sdk/ravynOS-arm64.sdk" ]; then
    echo "F116-build: cloning arm64 SDK into $OBJROOT/sdk"
    cp -cR "$SDK" "$OBJROOT/sdk/ravynOS-arm64.sdk"
fi
SDK=$OBJROOT/sdk/ravynOS-arm64.sdk
printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s/usr/bin/clang" --target=aarch64-apple-darwin "$@"\n' "$TC" > "$OBJROOT/tools/clang-arm64"
printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s/usr/bin/clang++" --target=aarch64-apple-darwin "$@"\n' "$TC" > "$OBJROOT/tools/clang++-arm64"
chmod +x "$OBJROOT/tools/clang-arm64" "$OBJROOT/tools/clang++-arm64"
export CC="$OBJROOT/tools/clang-arm64" CXX="$OBJROOT/tools/clang++-arm64"
export MAKEOBJDIRPREFIX="$OBJROOT"
export MAKESYSPATH="$ROOT/BSD/share/mk"
export SYSROOT_DIR="$SYSROOT"
export RAVYN_SDKROOT="$SDK"
export TARGET_ARCH=arm64
export HOST_CC=/usr/bin/clang HOST_CXX=/usr/bin/clang++
export CFLAGS="-Wno-incompatible-sysroot"
unset MACOSX_DEPLOYMENT_TARGET
command -v bison >/dev/null && export YACC="$(command -v bison) -y"
command -v flex >/dev/null && export LEX="$(command -v flex)"

VARS="ROOT_SOURCE_DIR ARCH_CONFIGS KERNEL_CONFIGS \
PROD_VERSION PROD_FAMILY DEVEL DARWIN_VERSION LLVM_VERSION_MAJOR \
LLVM_VERSION_MINOR LLVM_VERSION_PATCH LLVM_VERSION PROD_MAJOR PROD_MINOR \
PROD_PATCH DARWIN_MAJOR DARWIN_MINOR DARWIN_PATCH MACOS_VERSION_MIN \
MACOSX_DEPLOYMENT_TARGET RUNTIME_SPEC_PATH OPSYS MACHINE BuildArch CpuArch \
XNU_SOURCE_DIR KEXT_SOURCE_DIR SDK_SOURCE_DIR PLATFORM_SOURCE_DIR \
RAVYN_SDKROOT_MACOSX TARGET_TRIPLE \
SRCTOP SRCROOT \
MK_AUTO_OBJ MK_UNIFIED_OBJDIR HOST_AR HOST_LD"
set --
export SUBDIR=""
for v in $VARS; do
    val=$(env -u SUBDIR bmake -V "$v" 2>/dev/null || true)
    [ -n "$val" ] && set -- "$@" "$v=$val"
done
unset SUBDIR
set -- "$@" TARGET_ARCH=arm64 SYSROOT_DIR="$SYSROOT" RAVYN_SDKROOT="$SDK" \
    MAKEOBJDIRPREFIX="$OBJROOT" HOST_CC=/usr/bin/clang HOST_CXX=/usr/bin/clang++ \
    ROOT_BINARY_DIR="$BUILD" TOOLCHAIN="$TC" TOOLS="$TC/usr/bin"

ASFWREL=System/Library/Frameworks/ApplicationServices.framework/Versions/A/Frameworks
if [ ! -d "$SYSROOT/$ASFWREL/ATS.framework" ] && [ -d "$BUILD/sysroot-arm64/$ASFWREL" ]; then
    echo "F116-build: seed ApplicationServices subframeworks into $SYSROOT"
    mkdir -p "$SYSROOT/$ASFWREL"
    cp -Rf "$BUILD/sysroot-arm64/$ASFWREL/." "$SYSROOT/$ASFWREL/"
fi

_lock() {
    _deadline=$(( $(date +%s) + 900 ))
    until mkdir "$COORD/buildlock" 2>/dev/null; do
        [ "$(date +%s)" -lt "$_deadline" ] || { echo "F116-build: FAIL buildlock busy >900s" >&2; exit 1; }
        sleep 2
    done
    printf 'F116 %s F116-build\n' "$$" > "$COORD/buildlock/owner"
    trap '_unlock' EXIT INT TERM
}
_unlock() {
    rm -rf "$COORD/buildlock"
    trap - EXIT INT TERM
}

for fw in $FW_LIST; do
    echo "F116-build: building $fw (jobs $JOBS)"
    bmake -C "$ROOT/Frameworks/$fw" "$@" -j"$JOBS" "$fw" \
        || { echo "F116-build: FAIL build $fw" >&2; exit 1; }
    echo "F116-build: staging $fw"
    _lock
    if ! bmake -C "$ROOT/Frameworks/$fw" "$@" fmwk-install-hook; then
        _unlock
        echo "F116-build: FAIL stage $fw" >&2
        exit 1
    fi
    _unlock
done
echo "F116-build: PASS"
