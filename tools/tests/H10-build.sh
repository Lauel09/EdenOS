#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
PARENT=$ROOT
while [ "$PARENT" != / ] && [ ! -d "$PARENT/build" ]; do PARENT=$(dirname "$PARENT"); done
[ -d "$PARENT/build" ] || { echo "H10-build: no eden build dir above $ROOT" >&2; exit 1; }
BUILD=$PARENT/build
COORD=$PARENT/coord
LANE=H10
SYSROOT=$BUILD/sysroot-$LANE
OBJROOT=$BUILD/out/arm64-obj-$LANE
SDKS=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs
SDK=$SDKS/ravynOS-arm64-$LANE.sdk
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
WHAT=${1:-all}
[ -d "$SYSROOT" ] || { echo "H10-build: missing $SYSROOT" >&2; exit 1; }
[ -d "$SDK" ] || { echo "H10-build: missing $SDK" >&2; exit 1; }

mkdir -p "$OBJROOT/tools"
printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s/usr/bin/clang" --target=aarch64-apple-darwin "$@"\n' "$TC" > "$OBJROOT/tools/clang-arm64"
printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s/usr/bin/clang++" --target=aarch64-apple-darwin "$@"\n' "$TC" > "$OBJROOT/tools/clang++-arm64"
chmod +x "$OBJROOT/tools/clang-arm64" "$OBJROOT/tools/clang++-arm64"

_deadline=$(( $(date +%s) + 1800 ))
until mkdir "$COORD/buildlock" 2>/dev/null; do
    [ "$(date +%s)" -lt "$_deadline" ] || { echo "H10-build: buildlock busy >1800s" >&2; exit 1; }
    sleep 5
done
printf 'H10 %s H10-build %s\n' "$$" "$WHAT" > "$COORD/buildlock/owner"
trap 'rm -rf "$COORD/buildlock"' EXIT INT TERM

COMMON="TARGET_ARCH=arm64 CpuArch=aarch64 MACHINE=arm64 MACOS_VERSION_MIN=10.15 MK_AUTO_OBJ=yes MKOBJDIRS=auto MAKEOBJDIRPREFIX=$OBJROOT \
SYSROOT_DIR=$SYSROOT RAVYN_SDKROOT=$SDK ROOT_BINARY_DIR=$BUILD \
SDK_SOURCE_DIR=$ROOT/Developer/ravynOS.sdk ROOT_SOURCE_DIR=$ROOT SRCTOP=$ROOT SRCROOT=$ROOT OBJTOP=$BUILD \
TOOLCHAIN=$TC TOOLS=$TC/usr/bin AR=$TC/usr/bin/ar RANLIB=$TC/usr/bin/ranlib \
LD=$TC/usr/bin/ld64 NM=$TC/usr/bin/nm STRIP=$TC/usr/bin/strip LIPO=$TC/usr/bin/lipo \
HOST_CC=/usr/bin/clang HOST_CXX=/usr/bin/clang++ \
CC=$OBJROOT/tools/clang-arm64 CXX=$OBJROOT/tools/clang++-arm64"

build_libsystem_c() {
    echo "== libsystem_c =="
    env -u SUBDIR -u MACOSX_DEPLOYMENT_TARGET MAKESYSPATH=$ROOT/BSD/share/mk \
        bmake -C "$ROOT/Libraries/Libsystem/libsystem_c" -j4 $COMMON all
}

build_objc4() {
    echo "== objc4 =="
    env -u SUBDIR -u MACOSX_DEPLOYMENT_TARGET MAKESYSPATH=$ROOT/BSD/share/mk \
        bmake -C "$ROOT/Libraries/objc4" -j4 $COMMON all
}

case "$WHAT" in
    libsystem_c) build_libsystem_c ;;
    objc4) build_objc4 ;;
    all) build_libsystem_c; build_objc4 ;;
    *) echo "usage: H10-build.sh [libsystem_c|objc4|all]" >&2; exit 2 ;;
esac
echo "H10-build: PASS $WHAT"
shasum -a 256 "$SYSROOT/usr/lib/system/libsystem_c.dylib" "$SYSROOT/usr/lib/libobjc.A.dylib" 2>/dev/null || true
