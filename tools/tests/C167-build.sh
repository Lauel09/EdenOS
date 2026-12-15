#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
LOCAL=0
for _arg in "$@"; do
    [ "$_arg" = "--local" ] && LOCAL=1
done
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BUILD=
for cand in "$ROOT/../../build" "$ROOT/../build"; do
    if [ -d "$cand/Developer" ] || [ -d "$cand/sysroot-arm64-good" ]; then
        BUILD=$(CDPATH= cd -- "$cand" && pwd -P)
        break
    fi
done
[ -n "$BUILD" ] || { echo "C167-build: FAIL no build dir" >&2; exit 1; }
COORD=$(CDPATH= cd -- "$BUILD/../coord" && pwd -P)
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
SYSROOT=$BUILD/sysroot-C167
OBJ=$BUILD/out/arm64-obj-C167
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
cd "$ROOT" || exit 1

_deadline=$(( $(date +%s) + 1800 ))
until mkdir "$COORD/buildlock" 2>/dev/null; do
    [ "$(date +%s)" -lt "$_deadline" ] || { echo "C167-build: FAIL buildlock busy" >&2; exit 1; }
    sleep 2
done
printf 'C167 %s C167-build\n' "$$" > "$COORD/buildlock/owner"
trap 'rm -rf "$COORD/buildlock"' EXIT INT TERM

export MAKEOBJDIRPREFIX="$OBJ"
export MAKESYSPATH="$ROOT/BSD/share/mk"
export SYSROOT_DIR="$SYSROOT" RAVYN_SDKROOT="$SDK" TARGET_ARCH=arm64
export HOST_CC=/usr/bin/clang HOST_CXX=/usr/bin/clang++
unset MACOSX_DEPLOYMENT_TARGET
BM_ARGS="TARGET_ARCH=arm64 ROOT_SOURCE_DIR=$ROOT SRCTOP=$ROOT SRCROOT=$ROOT ROOT_BINARY_DIR=$BUILD OBJTOP=$BUILD SYSROOT_DIR=$SYSROOT MAKEOBJDIRPREFIX=$OBJ RAVYN_SDKROOT=$SDK"
VARS="ROOT_SOURCE_DIR ROOT_BINARY_DIR TARGET_ARCH ARCH_CONFIGS KERNEL_CONFIGS PROD_VERSION PROD_FAMILY DEVEL DARWIN_VERSION LLVM_VERSION_MAJOR LLVM_VERSION_MINOR LLVM_VERSION_PATCH LLVM_VERSION PROD_MAJOR PROD_MINOR PROD_PATCH DARWIN_MAJOR DARWIN_MINOR DARWIN_PATCH MACOS_VERSION_MIN RUNTIME_SPEC_PATH OPSYS MACHINE BuildArch CpuArch XNU_SOURCE_DIR KEXT_SOURCE_DIR SDK_SOURCE_DIR PLATFORM_SOURCE_DIR RAVYN_SDKROOT_MACOSX TARGET_TRIPLE TOOLCHAIN TOOLS SRCTOP OBJTOP SRCROOT OBJROOT MK_AUTO_OBJ MK_UNIFIED_OBJDIR HOST_AR HOST_LD RAVYN_SDKROOT"
set --
export SUBDIR=""
for v in $VARS; do
    val=$(env -u SUBDIR bmake $BM_ARGS -V "$v" 2>/dev/null || true)
    [ -n "$val" ] && set -- "$@" "$v=$val"
done
unset SUBDIR
set -- "$@" TARGET_ARCH=arm64 CpuArch=arm64 SYSROOT_DIR="$SYSROOT" RAVYN_SDKROOT="$SDK" MAKEOBJDIRPREFIX="$OBJ" HOST_CC=/usr/bin/clang HOST_CXX=/usr/bin/clang++
_wrapdir="$OBJ/tools"
mkdir -p "$_wrapdir"
printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s/usr/bin/clang" --target=aarch64-apple-darwin "$@"\n' "$TC" > "$_wrapdir/clang-arm64"
printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s/usr/bin/clang++" --target=aarch64-apple-darwin "$@"\n' "$TC" > "$_wrapdir/clang++-arm64"
chmod +x "$_wrapdir/clang-arm64" "$_wrapdir/clang++-arm64"
export CC="$_wrapdir/clang-arm64" CXX="$_wrapdir/clang++-arm64" LD="$TC/usr/bin/ld64" HOST_LD="$TC/usr/bin/ld64"
cd "$ROOT/Libraries/Libsystem/libxpc"
env -u SUBDIR bmake $BM_ARGS "$@" -j4 all
[ -f "$SYSROOT/usr/lib/system/libxpc.dylib" ] || { echo "C167-build: FAIL libxpc.dylib not staged" >&2; exit 1; }

mkdir -p "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share"
"$CC" --sysroot="$SDK" -mmacos-version-min=10.15 -fblocks -Wall \
    -o "$SYSROOT/usr/local/bin/C167-probe" "$ROOT/tools/tests/C167-probe.c" \
    -L"$SYSROOT/usr/lib/system" -lxpc
cp -f "$ROOT/tools/tests/C167-guest-run.sh" "$SYSROOT/usr/local/bin/C167-guest-run.sh"
cp -f "$ROOT/tools/tests/C167-probe.host.txt" "$SYSROOT/usr/local/share/C167-probe.host.txt"
chmod +x "$SYSROOT/usr/local/bin/C167-guest-run.sh"
shasum -a 256 "$SYSROOT/usr/lib/system/libxpc.dylib" \
    "$SYSROOT/usr/local/bin/C167-probe" \
    "$SYSROOT/usr/local/share/C167-probe.host.txt" \
    "$SYSROOT/usr/local/bin/C167-guest-run.sh"
echo "C167-build: PASS libxpc + C167 probe staged"

if [ "$LOCAL" = 1 ]; then
    W="${TMPDIR:-/tmp}/c167local.$$"
    mkdir -p "$W"
    trap 'rm -rf "$W" "$COORD/buildlock"' EXIT INT TERM
    cp "$SYSROOT/usr/lib/system/libxpc.dylib" "$W/"
    DYLD_LIBRARY_PATH="$W" TZ=UTC0 "$SYSROOT/usr/local/bin/C167-probe" \
        > "$W/local.txt" 2> "$W/local.err"
    if cmp -s "$ROOT/tools/tests/C167-probe.host.txt" "$W/local.txt"; then
        echo "C167-local: PASS $(grep '^C167-END' "$W/local.txt")"
    else
        echo "C167-local: FAIL"
        diff "$ROOT/tools/tests/C167-probe.host.txt" "$W/local.txt" | head -40
        exit 1
    fi
fi
