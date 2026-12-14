#!/bin/sh
set -eu
LANE=F63
BASE=/Users/ariya/eden-os
WT=$BASE/wt/$LANE
SYSROOT=$BASE/build/sysroot-$LANE
OBJ=$BASE/build/out/arm64-obj-$LANE
OUT=$BASE/out/$LANE
LOCK=$BASE/coord/buildlock
BASE_SDK=$BASE/build/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
LANE_SDK=$OBJ/sdk/ravynOS-arm64.sdk
TC=$BASE/build/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
WRAP=$OBJ/tools
mkdir -p "$OUT" "$SYSROOT" "$WRAP" "$OBJ/sdk"
[ -d "$LANE_SDK" ] || cp -cR "$BASE_SDK" "$LANE_SDK"
if [ ! -x "$WRAP/clang-arm64" ]; then
  printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s/usr/bin/clang" --target=aarch64-apple-darwin "$@"\n' "$TC" > "$WRAP/clang-arm64"
  printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s/usr/bin/clang++" --target=aarch64-apple-darwin "$@"\n' "$TC" > "$WRAP/clang++-arm64"
  chmod +x "$WRAP/clang-arm64" "$WRAP/clang++-arm64"
fi
BM_ARGS="TARGET_ARCH=arm64 ROOT_SOURCE_DIR=$WT SRCTOP=$WT SRCROOT=$WT ROOT_BINARY_DIR=$BASE/build OBJTOP=$BASE/build SYSROOT_DIR=$SYSROOT MAKEOBJDIRPREFIX=$OBJ RAVYN_SDKROOT=$LANE_SDK"
VARS="ROOT_SOURCE_DIR ROOT_BINARY_DIR TARGET_ARCH ARCH_CONFIGS KERNEL_CONFIGS PROD_VERSION PROD_FAMILY DEVEL DARWIN_VERSION LLVM_VERSION_MAJOR LLVM_VERSION_MINOR LLVM_VERSION_PATCH LLVM_VERSION PROD_MAJOR PROD_MINOR PROD_PATCH DARWIN_MAJOR DARWIN_MINOR DARWIN_PATCH MACOS_VERSION_MIN MACOSX_DEPLOYMENT_TARGET RUNTIME_SPEC_PATH OPSYS MACHINE BuildArch CpuArch XNU_SOURCE_DIR KEXT_SOURCE_DIR SDK_SOURCE_DIR PLATFORM_SOURCE_DIR RAVYN_SDKROOT RAVYN_SDKROOT_MACOSX SYSROOT_DIR TARGET_TRIPLE MAKEOBJDIRPREFIX TOOLCHAIN TOOLS SRCTOP OBJTOP SRCROOT OBJROOT MK_AUTO_OBJ MK_UNIFIED_OBJDIR HOST_CC HOST_CXX HOST_LD"
set --
export SUBDIR=""
for v in $VARS; do
  val=$(env -u SUBDIR bmake -C "$WT" $BM_ARGS -V "$v" 2>/dev/null || true)
  [ -n "$val" ] && set -- "$@" "$v=$val"
done
unset SUBDIR
set -- "$@" TARGET_ARCH=arm64 SYSROOT_DIR="$SYSROOT" RAVYN_SDKROOT="$LANE_SDK" \
  MAKEOBJDIRPREFIX="$OBJ" HOST_CC=/usr/bin/clang HOST_CXX=/usr/bin/clang++ \
  ROOT_BINARY_DIR="$BASE/build" OBJROOT="$BASE/build" TOOLCHAIN="$TC" TOOLS="$TC/usr/bin" LD="$TC/usr/bin/ld64"

deadline=$(( $(date +%s) + 900 ))
until mkdir "$LOCK" 2>/dev/null; do
  [ "$(date +%s)" -lt "$deadline" ] || { echo "LOCK TIMEOUT"; exit 1; }
  sleep 5
done
trap 'rm -rf "$LOCK" 2>/dev/null || true' EXIT
cd "$WT"
env CC="$WRAP/clang-arm64" CXX="$WRAP/clang++-arm64" MAKEOBJDIRPREFIX="$OBJ" \
  bmake -m "$WT/BSD/share/mk" -C Frameworks/Foundation -j4 "$@" all
FWK="$OBJ$WT/Frameworks/Foundation/Foundation.framework"
if [ "${STAGE:-yes}" = yes ] && [ -d "$FWK" ]; then
  rm -rf "$SYSROOT/System/Library/Frameworks/Foundation.framework"
  cp -R "$FWK" "$SYSROOT/System/Library/Frameworks/"
  echo "STAGED $(shasum -a 256 "$SYSROOT/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation")"
fi
echo BUILD-DONE
