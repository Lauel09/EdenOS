#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BASE=${EDEN_BUILD_DIR:-$(CDPATH= cd -- "$ROOT/../../build" && pwd -P)}
SYSROOT=${SYSROOT:-$BASE/sysroot-C119}
OBJ=${MAKEOBJDIRPREFIX:-$BASE/out/arm64-obj-C119}
SDK=$BASE/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
TC=$BASE/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
COORD=$BASE/../coord
OUT=${LANE_OUT:-$ROOT/out/C119}
LOG=$OUT/build.log
CC=$TC/usr/bin/clang
mkdir -p "$OUT" "$OUT/bin" "$SYSROOT/usr/lib/system" "$SYSROOT/usr/local/bin" "$OBJ"

LOCKED=0
lock_acquire() {
    _deadline=$(( $(date +%s) + 1800 ))
    until mkdir "$COORD/buildlock" 2>/dev/null; do
        [ "$(date +%s)" -lt "$_deadline" ] || {
            echo "C119-build: FAIL buildlock busy >1800s (owner: $(cat "$COORD/buildlock/owner" 2>/dev/null))" >&2
            exit 1
        }
        sleep 10
    done
    printf 'C119 %s C119-build\n' "$$" > "$COORD/buildlock/owner"
    LOCKED=1
}
lock_release() { [ "$LOCKED" = 1 ] && rm -rf "$COORD/buildlock"; LOCKED=0; }
trap 'lock_release' EXIT INT TERM

lock_acquire
SDK_XPC=$SDK/usr/lib/system/libxpc.dylib
SDK_TBD=$SDK/usr/lib/system/libxpc.tbd
BAK=$OUT/sdk-bak
rm -rf "$BAK"
mkdir -p "$BAK"
[ -f "$SDK_XPC" ] && cp -p "$SDK_XPC" "$BAK/libxpc.dylib"
[ -f "$SDK_TBD" ] && cp -p "$SDK_TBD" "$BAK/libxpc.tbd"
restore_sdk() {
    if [ -f "$BAK/libxpc.dylib" ]; then cp -p "$BAK/libxpc.dylib" "$SDK_XPC"; fi
    if [ -f "$BAK/libxpc.tbd" ]; then cp -p "$BAK/libxpc.tbd" "$SDK_TBD"; fi
    return 0
}
trap 'restore_sdk; lock_release' EXIT INT TERM

_wrapdir="$OBJ/tools"
mkdir -p "$_wrapdir"
printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s/usr/bin/clang" --target=aarch64-apple-darwin "$@"\n' "$TC" > "$_wrapdir/clang-arm64-c119"
printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s/usr/bin/clang++" --target=aarch64-apple-darwin "$@"\n' "$TC" > "$_wrapdir/clang++-arm64-c119"
chmod +x "$_wrapdir/clang-arm64-c119" "$_wrapdir/clang++-arm64-c119"
export CC="$_wrapdir/clang-arm64-c119" CXX="$_wrapdir/clang++-arm64-c119"
export MAKEOBJDIRPREFIX="$OBJ"
export MAKESYSPATH="$ROOT/BSD/share/mk"
export SYSROOT_DIR="$SYSROOT"
export RAVYN_SDKROOT="$SDK"
export TARGET_ARCH=arm64
export HOST_CC=/usr/bin/clang HOST_CXX=/usr/bin/clang++
export CFLAGS="-Wno-incompatible-sysroot"
unset MACOSX_DEPLOYMENT_TARGET
cd "$ROOT"
VARS="ROOT_SOURCE_DIR ROOT_BINARY_DIR ARCH_CONFIGS KERNEL_CONFIGS PROD_VERSION PROD_FAMILY DEVEL DARWIN_VERSION LLVM_VERSION_MAJOR LLVM_VERSION_MINOR LLVM_VERSION_PATCH LLVM_VERSION PROD_MAJOR PROD_MINOR PROD_PATCH DARWIN_MAJOR DARWIN_MINOR DARWIN_PATCH MACOS_VERSION_MIN RUNTIME_SPEC_PATH OPSYS MACHINE BuildArch CpuArch XNU_SOURCE_DIR KEXT_SOURCE_DIR SDK_SOURCE_DIR PLATFORM_SOURCE_DIR RAVYN_SDKROOT_MACOSX TARGET_TRIPLE TOOLCHAIN TOOLS SRCTOP OBJTOP SRCROOT OBJROOT MK_AUTO_OBJ MK_UNIFIED_OBJDIR HOST_AR HOST_LD"
set --
export SUBDIR=""
for v in $VARS; do
    case $v in
    ROOT_BINARY_DIR|OBJTOP) continue ;;
    esac
    val=$(env -u SUBDIR bmake -V "$v" ROOT_BINARY_DIR=$BASE 2>/dev/null || true)
    [ -n "$val" ] && set -- "$@" "$v=$val"
done
set -- "$@" "ROOT_BINARY_DIR=$BASE" "OBJTOP=$BASE"
unset SUBDIR
bmake -C "$ROOT/Libraries/Libsystem/libxpc" "$@" TARGET_ARCH=arm64 SYSROOT_DIR=$SYSROOT RAVYN_SDKROOT=$SDK MAKEOBJDIRPREFIX=$OBJ HOST_CC=/usr/bin/clang HOST_CXX=/usr/bin/clang++ -j4 all >>"$LOG" 2>&1 || {
    echo "C119-build: FAIL libxpc build (log $LOG)" >&2
    exit 1
}
echo "C119-build: libxpc built"
restore_sdk

build_probe() {
    name=$1
    src=$2
    $CC --target=aarch64-apple-darwin19 -mmacos-version-min=10.15 -fblocks -O1 -g \
        -Wno-incompatible-pointer-types-discards-qualifiers -Wno-nonnull \
        --sysroot="$SDK" -Wl,-no_uuid \
        -o "$OUT/bin/$name" "$ROOT/tools/tests/$src" \
        -L"$SYSROOT/usr/lib/system" -lxpc -ldispatch -L"$SDK/usr/lib" -lSystem >>"$LOG" 2>&1 || {
        echo "C119-build: FAIL probe build $name (log $LOG)" >&2
        exit 1
    }
    cp -f "$OUT/bin/$name" "$SYSROOT/usr/local/bin/$name"
}

if [ -f "$ROOT/tools/tests/C119-more.c" ]; then build_probe C119-more C119-more.c; fi
if [ -f "$ROOT/tools/tests/C119-spi.c" ]; then build_probe C119-spi C119-spi.c; fi
if [ -f "$ROOT/tools/tests/C119-xpc.c" ]; then build_probe C119-xpc C119-xpc.c; fi
if [ -f "$ROOT/tools/tests/C117-more.c" ]; then build_probe C117-more C117-more.c; fi
if [ -f "$ROOT/tools/tests/C117-spi.c" ]; then build_probe C117-spi C117-spi.c; fi
if [ -f "$ROOT/tools/tests/C117-xpc.c" ]; then build_probe C117-xpc C117-xpc.c; fi
if [ -f "$ROOT/tools/tests/C113-xpc.c" ]; then build_probe C113-xpc C113-xpc.c; fi
build_probe C103-xpc2 C103-xpc2.c
build_probe C103-xpc3 C103-xpc3.c
build_probe C103-xpc-dispatch C103-xpc-dispatch.c

for f in usr/lib/system/libxpc.dylib usr/local/bin/C119-more usr/local/bin/C119-spi usr/local/bin/C119-xpc usr/local/bin/C117-more usr/local/bin/C117-spi usr/local/bin/C117-xpc usr/local/bin/C113-xpc usr/local/bin/C103-xpc2 usr/local/bin/C103-xpc3 usr/local/bin/C103-xpc-dispatch; do
    [ -f "$SYSROOT/$f" ] && printf 'C119-artifact %s %s\n' "$f" "$(shasum -a 256 "$SYSROOT/$f" | cut -d' ' -f1)"
done | tee "$OUT/artifacts.txt"
echo "C119-build: PASS (see $LOG)"
