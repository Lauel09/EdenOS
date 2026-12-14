#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BASE=
for b in "$ROOT/../build" "$ROOT/../../build"; do
    if [ -x "$b/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin/clang" ]; then
        BASE=$(CDPATH= cd -- "$b" && pwd -P)
        break
    fi
done
[ -n "$BASE" ] || { echo "C80-build: FAIL no build tree with Developer/" >&2; exit 2; }
COORD=$(CDPATH= cd -- "$BASE/../coord" && pwd -P)
SYSROOT=${SYSROOT:-$BASE/sysroot-C80}
OBJ=${MAKEOBJDIRPREFIX:-$BASE/out/arm64-obj-C80}
SDK=$BASE/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
TC=$BASE/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
OUT=$ROOT/out/C80
LOG=$OUT/build.log

mkdir -p "$OUT" || exit 2
[ -d "$SDK" ] || { echo "C80-build: SKIP no arm64 SDK at $SDK" >&2; exit 2; }
[ -x "$TC/usr/bin/clang" ] || { echo "C80-build: SKIP toolchain missing" >&2; exit 2; }

mkdir -p "$OUT/osfix/os"
ln -sf "$SDK/System/Library/Frameworks/Kernel.framework/Versions/A/PrivateHeaders/os/log.h" "$OUT/osfix/os/log.h"

deadline=$(( $(date +%s) + 2400 ))
until mkdir "$COORD/buildlock" 2>/dev/null; do
    [ "$(date +%s)" -lt "$deadline" ] || {
        echo "C80-build: FAIL buildlock busy >2400s (owner: $(cat "$COORD/buildlock/owner" 2>/dev/null))" >&2
        exit 1
    }
    sleep 5
done
printf 'C80 %s C80-build\n' "$$" > "$COORD/buildlock/owner"
SDK_SNAP=$OUT/sdk-snap
rm -rf "$SDK_SNAP"
mkdir -p "$SDK_SNAP"
cp -p "$SDK/usr/lib/system/libsystem_info.dylib" "$SDK_SNAP/libsystem_info.dylib" 2>/dev/null || true
cp -p "$SDK/usr/lib/system/libsystem_info.tbd" "$SDK_SNAP/libsystem_info.tbd" 2>/dev/null || true
restore_sdk() {
    [ -f "$SDK_SNAP/libsystem_info.dylib" ] && cp -p "$SDK_SNAP/libsystem_info.dylib" "$SDK/usr/lib/system/libsystem_info.dylib"
    [ -f "$SDK_SNAP/libsystem_info.tbd" ] && cp -p "$SDK_SNAP/libsystem_info.tbd" "$SDK/usr/lib/system/libsystem_info.tbd"
    rm -rf "$COORD/buildlock"
}
trap restore_sdk EXIT INT TERM

: > "$LOG"
_wrapdir="$OBJ/tools"
mkdir -p "$_wrapdir" "$OBJ"
printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s/usr/bin/clang" --target=aarch64-apple-darwin "$@"\n' "$TC" > "$_wrapdir/clang-arm64"
printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s/usr/bin/clang++" --target=aarch64-apple-darwin "$@"\n' "$TC" > "$_wrapdir/clang++-arm64"
chmod +x "$_wrapdir/clang-arm64" "$_wrapdir/clang++-arm64"
export CC="$_wrapdir/clang-arm64" CXX="$_wrapdir/clang++-arm64"
export MAKEOBJDIRPREFIX="$OBJ"
export MAKESYSPATH="$ROOT/BSD/share/mk"
export SYSROOT_DIR="$SYSROOT"
export RAVYN_SDKROOT="$SDK"
export TARGET_ARCH=arm64
export HOST_CC=/usr/bin/clang HOST_CXX=/usr/bin/clang++
export CFLAGS="-Wno-incompatible-sysroot"
unset MACOSX_DEPLOYMENT_TARGET
cd "$ROOT" || exit 1
VARS="ROOT_SOURCE_DIR ROOT_BINARY_DIR ARCH_CONFIGS KERNEL_CONFIGS PROD_VERSION PROD_FAMILY DEVEL DARWIN_VERSION LLVM_VERSION_MAJOR LLVM_VERSION_MINOR LLVM_VERSION_PATCH LLVM_VERSION PROD_MAJOR PROD_MINOR PROD_PATCH DARWIN_MAJOR DARWIN_MINOR DARWIN_PATCH MACOS_VERSION_MIN RUNTIME_SPEC_PATH OPSYS MACHINE BuildArch CpuArch XNU_SOURCE_DIR KEXT_SOURCE_DIR SDK_SOURCE_DIR PLATFORM_SOURCE_DIR RAVYN_SDKROOT_MACOSX TARGET_TRIPLE TOOLCHAIN TOOLS SRCTOP OBJTOP SRCROOT OBJROOT MK_AUTO_OBJ MK_UNIFIED_OBJDIR HOST_AR HOST_LD"
set --
export SUBDIR=""
WTBUILD=$(CDPATH= cd -- "$ROOT/.." 2>/dev/null && pwd -P)/build
for v in $VARS; do
    val=$(env -u SUBDIR bmake -V "$v" 2>/dev/null || true)
    case $val in
    "$WTBUILD"*) val=$BASE${val#"$WTBUILD"} ;;
    "$ROOT/../build"*) val=$BASE${val#"$ROOT/../build"} ;;
    esac
    [ -n "$val" ] && set -- "$@" "$v=$val"
done
unset SUBDIR
CFLAGS_FULL=$(env -u SUBDIR bmake -C "$ROOT/Libraries/Libsystem/libsystem_info" "$@" TARGET_ARCH=arm64 \
    SYSROOT_DIR=$SYSROOT RAVYN_SDKROOT=$SDK MAKEOBJDIRPREFIX=$OBJ \
    HOST_CC=/usr/bin/clang HOST_CXX=/usr/bin/clang++ -V CFLAGS 2>/dev/null)
bmake -C "$ROOT/Libraries/Libsystem/libsystem_info" "$@" TARGET_ARCH=arm64 \
    SYSROOT_DIR=$SYSROOT RAVYN_SDKROOT=$SDK MAKEOBJDIRPREFIX=$OBJ \
    HOST_CC=/usr/bin/clang HOST_CXX=/usr/bin/clang++ \
    CFLAGS="-I$OUT/osfix $CFLAGS_FULL" -j4 all >>"$LOG" 2>&1 || {
    echo "C80-build: FAIL libsystem_info build (log $LOG)" >&2
    exit 1
}
shasum -a 256 "$SYSROOT/usr/lib/system/libsystem_info.dylib" | tee "$OUT/artifacts.txt"
echo "C80-build: OK (lock released)"
