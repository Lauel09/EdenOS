#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# C174: build libxpc for arm64 into the lane sysroot and stage the C174 probe,
# its host golden and the guest runner.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BUILD=
for cand in "$ROOT/../../build" "$ROOT/../build"; do
    if [ -d "$cand/Developer" ] || [ -d "$cand/sysroot-arm64-good" ]; then
        BUILD=$(CDPATH= cd -- "$cand" && pwd -P)
        break
    fi
done
[ -n "$BUILD" ] || { echo "C174-build: FAIL no build dir" >&2; exit 1; }
COORD=$(CDPATH= cd -- "$BUILD/../coord" && pwd -P)
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
SYSROOT=$BUILD/sysroot-C174
OBJ=$BUILD/out/arm64-obj-C174
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
cd "$ROOT" || exit 1

_deadline=$(( $(date +%s) + 1800 ))
until mkdir "$COORD/buildlock" 2>/dev/null; do
    [ "$(date +%s)" -lt "$_deadline" ] || { echo "C174-build: FAIL buildlock busy" >&2; exit 1; }
    sleep 2
done
printf 'C174 %s C174-build\n' "$$" > "$COORD/buildlock/owner"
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
[ -f "$SYSROOT/usr/lib/system/libxpc.dylib" ] || { echo "C174-build: FAIL libxpc.dylib not staged" >&2; exit 1; }

mkdir -p "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share"
"$CC" --sysroot="$SDK" -mmacos-version-min=10.15 -fblocks -Wall \
    -I "$ROOT/Libraries/Libsystem/libxpc" \
    -o "$SYSROOT/usr/local/bin/C174-probe" "$ROOT/tools/tests/C174-probe.c" \
    -L"$SYSROOT/usr/lib/system" -lxpc -ldispatch
cp -f "$ROOT/tools/tests/C174-guest-run.sh" "$SYSROOT/usr/local/bin/C174-guest-run.sh"
cp -f "$ROOT/tools/tests/C174-probe.host.txt" "$SYSROOT/usr/local/share/C174-probe.host.txt"
chmod +x "$SYSROOT/usr/local/bin/C174-guest-run.sh"
shasum -a 256 "$SYSROOT/usr/lib/system/libxpc.dylib" \
    "$SYSROOT/usr/local/bin/C174-probe" \
    "$SYSROOT/usr/local/share/C174-probe.host.txt" \
    "$SYSROOT/usr/local/bin/C174-guest-run.sh"
echo "C174-build: PASS libxpc + C174 probe staged"
