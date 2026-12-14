#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# C78 libdispatch build: cross-build libdispatch for arm64 into $SYSROOT
# (default <build>/sysroot-C78) under the coord build lock, with a private
# overlay carrying the C78 dispatch header changes, then report shas.
# The SDK copies the dylib into its own usr/lib/system during the link, so the
# script snapshots and restores the SDK copies (shared tree stays untouched).
#   tools/tests/C78-build.sh
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BASE=
for b in "$ROOT/../build" "$ROOT/../../build"; do
    if [ -x "$b/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin/clang" ] &&
       [ -d "$b/sysroot-C78" ]; then
        BASE=$(CDPATH= cd -- "$b" && pwd -P)
        break
    fi
done
if [ -z "$BASE" ]; then
    for b in "$ROOT/../build" "$ROOT/../../build"; do
        if [ -x "$b/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin/clang" ]; then
            BASE=$(CDPATH= cd -- "$b" && pwd -P)
            break
        fi
    done
fi
[ -n "$BASE" ] || { echo "C78-build: FAIL no build tree with Developer/" >&2; exit 2; }
COORD=
for c in "$BASE/../coord" "$ROOT/../../coord" "$ROOT/../coord"; do
    if [ -d "$c" ]; then COORD=$(CDPATH= cd -- "$c" && pwd -P); break; fi
done
[ -n "$COORD" ] || { echo "C78-build: FAIL no coord directory for buildlock" >&2; exit 2; }
SYSROOT=${SYSROOT:-$BASE/sysroot-C78}
OBJ=${MAKEOBJDIRPREFIX:-$BASE/out/arm64-obj-C78}
SDK=$BASE/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
TC=$BASE/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
OUT=$ROOT/out/C78
LOG=$OUT/build.log

mkdir -p "$OUT" || exit 2
[ -d "$SDK" ] || { echo "C78-build: SKIP no arm64 SDK at $SDK" >&2; exit 2; }
[ -x "$TC/usr/bin/clang" ] || { echo "C78-build: SKIP toolchain missing" >&2; exit 2; }

OVL=$OUT/sdk-overlay
rm -rf "$OVL"
mkdir -p "$OVL/dispatch"
for h in object.h queue.h workloop.h; do
    cp -f "$ROOT/Developer/ravynOS.sdk/usr/include/dispatch/$h" "$OVL/dispatch/$h" || exit 2
done

deadline=$(( $(date +%s) + 2400 ))
until mkdir "$COORD/buildlock" 2>/dev/null; do
    [ "$(date +%s)" -lt "$deadline" ] || {
        echo "C78-build: FAIL buildlock busy >2400s (owner: $(cat "$COORD/buildlock/owner" 2>/dev/null))" >&2
        exit 1
    }
    sleep 5
done
printf 'C78 %s C78-build\n' "$$" > "$COORD/buildlock/owner"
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
_wrapdir="$OBJ/tools"
mkdir -p "$_wrapdir" "$OBJ"
printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s/usr/bin/clang" --target=aarch64-apple-darwin -I"%s" "$@"\n' "$TC" "$OVL" > "$_wrapdir/clang-arm64"
printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s/usr/bin/clang++" --target=aarch64-apple-darwin -I"%s" "$@"\n' "$TC" "$OVL" > "$_wrapdir/clang++-arm64"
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
JOBS=${JOBS:-4}
bmake -C "$ROOT/Libraries/Libsystem/libdispatch" "$@" TARGET_ARCH=arm64 \
    SYSROOT_DIR=$SYSROOT RAVYN_SDKROOT=$SDK MAKEOBJDIRPREFIX=$OBJ \
    HOST_CC=/usr/bin/clang HOST_CXX=/usr/bin/clang++ -j"$JOBS" all >>"$LOG" 2>&1 || {
    echo "C78-build: FAIL libdispatch build (log $LOG)" >&2
    exit 1
}
shasum -a 256 "$SYSROOT/usr/lib/system/libdispatch.dylib" | tee "$OUT/artifacts.txt"
nm -gU "$SYSROOT/usr/lib/system/libdispatch.dylib" | awk '{print $3}' | sort -u > "$OUT/exports.txt"
echo "C78-build: exports $(wc -l < "$OUT/exports.txt" | tr -d ' ')"
echo "C78-build: OK (lock released)"
