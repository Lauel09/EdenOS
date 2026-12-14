#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
_find_build() {
    for c in "$ROOT/../../build" "$ROOT/../build"; do
        [ -x "$c/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin/clang" ] && { echo "$c"; return 0; }
    done
    return 1
}
BUILD=$(_find_build) || { echo "F31-build: SKIP no toolchain build dir" >&2; exit 2; }
BASE=$(dirname "$BUILD")
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
SYSROOT=${F31_SYSROOT:-$BUILD/sysroot-F31}
OBJROOT=${F31_OBJROOT:-$BUILD/out/arm64-obj-F31}
COORD=$BASE/coord
JOBS=${JOBS:-4}
FW_LIST=${*:-CoreData}
cd "$ROOT" || exit 1

[ -d "$SDK" ] || { echo "F31-build: SKIP no arm64 SDK at $SDK" >&2; exit 2; }
[ -x "$TC/usr/bin/clang" ] || { echo "F31-build: SKIP toolchain clang missing" >&2; exit 2; }
[ -d "$SYSROOT" ] || { echo "F31-build: SKIP no sysroot $SYSROOT" >&2; exit 2; }

mkdir -p "$OBJROOT/tools"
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

_lock() {
    _deadline=$(( $(date +%s) + 900 ))
    until mkdir "$COORD/buildlock" 2>/dev/null; do
        [ "$(date +%s)" -lt "$_deadline" ] || { echo "F31-build: FAIL buildlock busy >900s" >&2; exit 1; }
        sleep 2
    done
    printf 'F31 %s F31-build\n' "$$" > "$COORD/buildlock/owner"
    trap '_unlock' EXIT INT TERM
}
_unlock() {
    rm -rf "$COORD/buildlock"
    trap - EXIT INT TERM
}

for fw in $FW_LIST; do
    echo "F31-build: building $fw (jobs $JOBS)"
    bmake -C "$ROOT/Frameworks/$fw" "$@" -j"$JOBS" "$fw" \
        || { echo "F31-build: FAIL build $fw" >&2; exit 1; }
    echo "F31-build: staging $fw"
    _lock
    if ! bmake -C "$ROOT/Frameworks/$fw" "$@" fmwk-install-hook; then
        _unlock
        echo "F31-build: FAIL stage $fw" >&2
        exit 1
    fi
    _unlock
done
echo "F31-build: PASS"
