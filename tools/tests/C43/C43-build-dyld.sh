#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Build dyld + libdyld for the C43 lane into build/sysroot-C43.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../../.." && pwd -P)
BUILD=$(CDPATH= cd -- "$ROOT/../../build" && pwd -P)
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
SYSROOT=$BUILD/sysroot-C43
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
OBJ=$BUILD/out/arm64-obj-C43
COORD=$ROOT/../../coord
cd "$ROOT" || exit 1
[ -d "$SDK" ] || { echo "C43-build-dyld: SKIP no arm64 SDK at $SDK" >&2; exit 2; }
[ -x "$TC/usr/bin/clang" ] || { echo "C43-build-dyld: SKIP toolchain clang missing" >&2; exit 2; }

_deadline=$(( $(date +%s) + 600 ))
until mkdir "$COORD/buildlock" 2>/dev/null; do
    [ "$(date +%s)" -lt "$_deadline" ] || { echo "C43-build-dyld: FAIL buildlock busy >600s" >&2; exit 1; }
    sleep 2
done
printf 'C43 %s C43-build-dyld\n' "$$" > "$COORD/buildlock/owner"
trap 'rm -rf "$COORD/buildlock"' EXIT INT TERM

_wrapdir="$OBJ/tools"
mkdir -p "$_wrapdir"
printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s/usr/bin/clang" --target=aarch64-apple-darwin "$@"\n' "$TC" > "$_wrapdir/clang-arm64"
printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s/usr/bin/clang++" --target=aarch64-apple-darwin "$@"\n' "$TC" > "$_wrapdir/clang++-arm64"
chmod +x "$_wrapdir/clang-arm64" "$_wrapdir/clang++-arm64"
export CC="$_wrapdir/clang-arm64" CXX="$_wrapdir/clang++-arm64"
export PATH="$_wrapdir:$PATH"
export MAKEOBJDIRPREFIX="$OBJ"
export MAKESYSPATH="$ROOT/BSD/share/mk"
export SYSROOT_DIR="$SYSROOT"
export RAVYN_SDKROOT="$SDK"
export TARGET_ARCH=arm64
export HOST_CC=/usr/bin/clang HOST_CXX=/usr/bin/clang++
export CFLAGS="-Wno-incompatible-sysroot"
unset MACOSX_DEPLOYMENT_TARGET

VARS="ROOT_SOURCE_DIR ROOT_BINARY_DIR ARCH_CONFIGS KERNEL_CONFIGS \
PROD_VERSION PROD_FAMILY DEVEL DARWIN_VERSION LLVM_VERSION_MAJOR \
LLVM_VERSION_MINOR LLVM_VERSION_PATCH LLVM_VERSION PROD_MAJOR PROD_MINOR \
PROD_PATCH DARWIN_MAJOR DARWIN_MINOR DARWIN_PATCH MACOS_VERSION_MIN \
MACOSX_DEPLOYMENT_TARGET RUNTIME_SPEC_PATH OPSYS MACHINE BuildArch CpuArch \
XNU_SOURCE_DIR KEXT_SOURCE_DIR SDK_SOURCE_DIR PLATFORM_SOURCE_DIR \
RAVYN_SDKROOT_MACOSX TARGET_TRIPLE \
TOOLCHAIN TOOLS SRCTOP OBJTOP SRCROOT OBJROOT \
MK_AUTO_OBJ MK_UNIFIED_OBJDIR HOST_AR HOST_LD"
set --
export SUBDIR=""
for v in $VARS; do
    val=$(env -u SUBDIR bmake -V "$v" 2>/dev/null || true)
    [ -n "$val" ] && set -- "$@" "$v=$val"
done
unset SUBDIR
set -- "$@" TARGET_ARCH=arm64 SYSROOT_DIR=$SYSROOT RAVYN_SDKROOT=$SDK \
    MAKEOBJDIRPREFIX=$OBJ HOST_CC=/usr/bin/clang \
    HOST_CXX=/usr/bin/clang++ \
    AR=$TC/usr/bin/ar RANLIB=$TC/usr/bin/ranlib LD=$TC/usr/bin/ld64

echo "C43-build-dyld: libdyld.dylib -> sysroot-C43"
bmake -C "$ROOT/Libraries/dyld" "$@" -j2 all SUBDIR=
echo "C43-build-dyld: /usr/lib/dyld -> sysroot-C43"
bmake -C "$ROOT/Libraries/dyld/dyld" "$@" -j2 all \
    'OBJS=${SRCS:S/.c$/.o/:S/.cpp$/.o/:S/.s$/.o/:S/.S$/.o/}'
shasum -a 256 "$SYSROOT/usr/lib/dyld" "$SYSROOT/usr/lib/system/libdyld.dylib"
echo "C43-build-dyld: OK"
