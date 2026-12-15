#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# C127 libdispatch + probe build: cross-build libdispatch for arm64 into
# $SYSROOT (default <build>/sysroot-C127) under the coord build lock, build
# tools/tests/C127-dispatch.c against the guest SDK, install it to
# $SYSROOT/usr/local/bin, then report artifact shas.
#   tools/tests/C127-build.sh
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BASE=
for b in "$ROOT/../build" "$ROOT/../../build"; do
    if [ -x "$b/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin/clang" ]; then
        BASE=$(CDPATH= cd -- "$b" && pwd -P)
        break
    fi
done
[ -n "$BASE" ] || { echo "C127-build: FAIL no build tree with Developer/" >&2; exit 2; }
COORD=$(CDPATH= cd -- "$BASE/../coord" && pwd -P)
SYSROOT=${SYSROOT:-$BASE/sysroot-C127}
OBJ=${MAKEOBJDIRPREFIX:-$BASE/out/arm64-obj-C127}
SDK=$BASE/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
TC=$BASE/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
OUT=${C127_OUT:-$ROOT/out/C127}
LOG=$OUT/build.log

mkdir -p "$OUT" "$OUT/bin" || exit 2
[ -d "$SDK" ] || { echo "C127-build: SKIP no arm64 SDK at $SDK" >&2; exit 2; }
[ -x "$TC/usr/bin/clang" ] || { echo "C127-build: SKIP toolchain missing" >&2; exit 2; }

deadline=$(( $(date +%s) + 2400 ))
until mkdir "$COORD/buildlock" 2>/dev/null; do
    [ "$(date +%s)" -lt "$deadline" ] || {
        echo "C127-build: FAIL buildlock busy >2400s (owner: $(cat "$COORD/buildlock/owner" 2>/dev/null))" >&2
        exit 1
    }
    sleep 5
done
printf 'C127 %s C127-build\n' "$$" > "$COORD/buildlock/owner"
SDK_SNAP=$OUT/sdk-snap
rm -rf "$SDK_SNAP"
mkdir -p "$SDK_SNAP"
cp -p "$SDK/usr/lib/system/libdispatch.dylib" "$SDK_SNAP/libdispatch.dylib" 2>/dev/null || true
cp -p "$SDK/usr/lib/system/libdispatch.tbd" "$SDK_SNAP/libdispatch.tbd" 2>/dev/null || true
restore_sdk() {
    [ -f "$SDK_SNAP/libdispatch.dylib" ] && cp -p "$SDK_SNAP/libdispatch.dylib" "$SDK/usr/lib/system/libdispatch.dylib"
    [ -f "$SDK_SNAP/libdispatch.tbd" ] && cp -p "$SDK_SNAP/libdispatch.tbd" "$SDK/usr/lib/system/libdispatch.tbd"
    rm -rf "$COORD/buildlock"
}
trap restore_sdk EXIT INT TERM

: > "$LOG"
OVERLAY=$OUT/sdk-overlay/Developer/ravynOS.sdk/usr/include
if [ ! -d "$OVERLAY/dispatch" ]; then
    mkdir -p "$OUT/sdk-overlay"
    git -C "$ROOT" archive HEAD Developer/ravynOS.sdk/usr/include/dispatch |
        tar -x -C "$OUT/sdk-overlay" || exit 2
fi
_wrapdir="$OBJ/tools"
mkdir -p "$_wrapdir" "$OBJ"
printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s/usr/bin/clang" --target=aarch64-apple-darwin -I"%s" "$@"\n' "$TC" "$OUT/sdk-overlay/Developer/ravynOS.sdk/usr/include" > "$_wrapdir/clang-arm64"
printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s/usr/bin/clang++" --target=aarch64-apple-darwin -I"%s" "$@"\n' "$TC" "$OUT/sdk-overlay/Developer/ravynOS.sdk/usr/include" > "$_wrapdir/clang++-arm64"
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
if [ "${C127_BUILD_DISPATCH:-0}" = 1 ]; then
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
bmake -C "$ROOT/Libraries/Libsystem/libdispatch" "$@" TARGET_ARCH=arm64 \
    SYSROOT_DIR=$SYSROOT RAVYN_SDKROOT=$SDK MAKEOBJDIRPREFIX=$OBJ \
    HOST_CC=/usr/bin/clang HOST_CXX=/usr/bin/clang++ -j4 all >>"$LOG" 2>&1 || {
    echo "C127-build: FAIL libdispatch build (log $LOG)" >&2
    exit 1
}
fi

build_probe() {
    name=$1
    src=$2
    "$TC/usr/bin/clang" --target=aarch64-apple-darwin19 -mmacos-version-min=10.15 \
        -fblocks -O1 -g -Wno-incompatible-sysroot -Wno-deprecated-declarations \
        --sysroot="$SDK" -Wl,-no_uuid \
        -o "$OUT/bin/$name" "$ROOT/tools/tests/$src" \
        -L"$SYSROOT/usr/lib/system" -ldispatch -L"$SDK/usr/lib" -lSystem >>"$LOG" 2>&1 || {
        echo "C127-build: FAIL probe build $name (log $LOG)" >&2
        exit 1
    }
    mkdir -p "$SYSROOT/usr/local/bin"
    cp -f "$OUT/bin/$name" "$SYSROOT/usr/local/bin/$name"
}
build_probe C127-dispatch C127-dispatch.c
mkdir -p "$SYSROOT/usr/local/share/C127"
cp -f "$ROOT/tools/tests/C127-dispatch.host.txt" "$SYSROOT/usr/local/share/C127/C127-dispatch.host.txt"

{
    for f in usr/lib/system/libdispatch.dylib usr/local/bin/C127-dispatch usr/local/share/C127/C127-dispatch.host.txt; do
        [ -f "$SYSROOT/$f" ] && printf 'C127-artifact %s %s\n' "$f" "$(shasum -a 256 "$SYSROOT/$f" | cut -d' ' -f1)"
    done
} | tee "$OUT/artifacts.txt"
echo "C127-build: OK (lock released)"
