#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# C39 libdispatch build: cross-build libdispatch for arm64 into $SYSROOT
# (default ../build/sysroot-C39) under the coord build lock, then report shas.
#   tools/tests/C39-build.sh [--probe]
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BASE=
for b in "$ROOT/../build" "$ROOT/../../build"; do
    if [ -d "$b/Developer" ]; then
        BASE=$(CDPATH= cd -- "$b" && pwd -P)
        break
    fi
done
[ -n "$BASE" ] || { echo "C39-build: FAIL no build tree with Developer/" >&2; exit 2; }
COORD=$(CDPATH= cd -- "$BASE/../coord" && pwd -P)
SYSROOT=${SYSROOT:-$BASE/sysroot-C39}
OBJ=${MAKEOBJDIRPREFIX:-$BASE/out/arm64-obj-C39}
SDK=$BASE/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
TC=$BASE/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
OUT=$ROOT/out/C39
LOG=$OUT/build.log
PROBE=0
for a in "$@"; do
    case $a in
    --probe) PROBE=1 ;;
    *) echo "C39-build: unknown arg $a" >&2; exit 5 ;;
    esac
done

mkdir -p "$OUT" || exit 2
[ -d "$SDK" ] || { echo "C39-build: SKIP no arm64 SDK at $SDK" >&2; exit 2; }
[ -x "$TC/usr/bin/clang" ] || { echo "C39-build: SKIP toolchain missing" >&2; exit 2; }

deadline=$(( $(date +%s) + 1200 ))
until mkdir "$COORD/buildlock" 2>/dev/null; do
    [ "$(date +%s)" -lt "$deadline" ] || {
        echo "C39-build: FAIL buildlock busy >1200s (owner: $(cat "$COORD/buildlock/owner" 2>/dev/null))" >&2
        exit 1
    }
    sleep 3
done
printf 'C39 %s C39-build\n' "$$" > "$COORD/buildlock/owner"
trap 'rm -rf "$COORD/buildlock"' EXIT INT TERM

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
for v in $VARS; do
    val=$(env -u SUBDIR bmake -V "$v" 2>/dev/null || true)
    case $val in
    "$ROOT/../build"*) val=$BASE${val#"$ROOT/../build"} ;;
    esac
    [ -n "$val" ] && set -- "$@" "$v=$val"
done
unset SUBDIR
bmake -C "$ROOT/Libraries/Libsystem/libdispatch" "$@" TARGET_ARCH=arm64 \
    SYSROOT_DIR=$SYSROOT RAVYN_SDKROOT=$SDK MAKEOBJDIRPREFIX=$OBJ \
    HOST_CC=/usr/bin/clang HOST_CXX=/usr/bin/clang++ -j4 all >>"$LOG" 2>&1 || {
    echo "C39-build: FAIL libdispatch build (log $LOG)" >&2
    exit 1
}
shasum -a 256 "$SYSROOT/usr/lib/system/libdispatch.dylib" | tee "$OUT/artifacts.txt"
nm -gU "$SYSROOT/usr/lib/system/libdispatch.dylib" | awk '{print $3}' | sort -u > "$OUT/exports.txt"
echo "C39-build: exports $(wc -l < "$OUT/exports.txt" | tr -d ' ')"
echo "C39-build: OK (lock released)"
