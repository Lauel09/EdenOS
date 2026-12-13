#!/bin/sh
# W7: build the host display/window/event probe + golden (with a key event
# injected into the probe's event port), then (arm64, under the build lock)
# SkyLight.framework and SkyLightServer; stage the probe and the server.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
SYSROOT=$BUILD/sysroot-arm64
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
COORD=$ROOT/../coord
OBJ=$ROOT/out/W7

mkdir -p "$OBJ"
[ -d "$SDK" ] || { echo "W7-build: SKIP no arm64 SDK at $SDK" >&2; exit 2; }
[ -x "$TC/usr/bin/clang" ] || { echo "W7-build: SKIP toolchain clang missing" >&2; exit 2; }

echo "W7-build: host probe (real SkyLight/CoreGraphics) + golden"
clang -O0 -Wall -Wextra -o "$OBJ/W7-display-window-probe" \
    "$ROOT/tools/tests/W7-display-window-probe.c" \
    -framework CoreGraphics -framework CoreFoundation -framework IOKit \
    -F/System/Library/PrivateFrameworks -framework SkyLight \
    || { echo "W7-build: FAIL host probe compile" >&2; exit 1; }
perl -e 'alarm 60; exec @ARGV' "$OBJ/W7-display-window-probe" \
    > "$OBJ/W7-display-window-probe.host.txt" 2>&1 || true
if ! diff -u "$ROOT/tools/tests/W7-display-window-probe.host.txt" \
        "$OBJ/W7-display-window-probe.host.txt"; then
    echo "W7-build: FAIL host golden differs (see $OBJ)" >&2
    exit 1
fi

_deadline=$(( $(date +%s) + 900 ))
until mkdir "$COORD/buildlock" 2>/dev/null; do
    [ "$(date +%s)" -lt "$_deadline" ] || { echo "W7-build: FAIL buildlock busy >900s" >&2; exit 1; }
    sleep 2
done
printf 'W7 %s build-skylight\n' "$$" > "$COORD/buildlock/owner"
trap 'rm -rf "$COORD/buildlock"' EXIT INT TERM

_wrapdir="$BUILD/out/arm64-obj/tools"
mkdir -p "$_wrapdir"
printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s/usr/bin/clang" --target=aarch64-apple-darwin "$@"\n' "$TC" > "$_wrapdir/clang-arm64"
printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s/usr/bin/clang++" --target=aarch64-apple-darwin "$@"\n' "$TC" > "$_wrapdir/clang++-arm64"
chmod +x "$_wrapdir/clang-arm64" "$_wrapdir/clang++-arm64"
MAKEFLAGS=${MAKEFLAGS:-}

VARS="ROOT_SOURCE_DIR ROOT_BINARY_DIR ARCH_CONFIGS KERNEL_CONFIGS \
PROD_VERSION PROD_FAMILY DEVEL DARWIN_VERSION LLVM_VERSION_MAJOR \
LLVM_VERSION_MINOR LLVM_VERSION_PATCH LLVM_VERSION PROD_MAJOR PROD_MINOR \
PROD_PATCH DARWIN_MAJOR DARWIN_MINOR DARWIN_PATCH MACOS_VERSION_MIN \
RUNTIME_SPEC_PATH OPSYS MACHINE BuildArch CpuArch \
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
    MAKEOBJDIRPREFIX=$BUILD/out/arm64-obj HOST_CC=/usr/bin/clang \
    HOST_CXX=/usr/bin/clang++
export CC="$_wrapdir/clang-arm64" CXX="$_wrapdir/clang++-arm64"
export MAKEOBJDIRPREFIX="$BUILD/out/arm64-obj"
export MAKESYSPATH="$ROOT/BSD/share/mk"
export SYSROOT_DIR="$SYSROOT" RAVYN_SDKROOT="$SDK" TARGET_ARCH=arm64
export HOST_CC=/usr/bin/clang HOST_CXX=/usr/bin/clang++
export CFLAGS="-Wno-incompatible-sysroot"
unset MACOSX_DEPLOYMENT_TARGET

echo "W7-build: bmake Frameworks/SkyLight (arm64)"
bmake -C "$ROOT/Frameworks/SkyLight" "$@" -j4 all \
    || { echo "W7-build: FAIL SkyLight" >&2; exit 1; }

echo "W7-build: bmake CoreServices/SkyLightServer (arm64)"
bmake -C "$ROOT/CoreServices/SkyLightServer" "$@" -j4 all \
    || { echo "W7-build: FAIL SkyLightServer" >&2; exit 1; }

echo "W7-build: staging probe"
mkdir -p "$SYSROOT/usr/local/bin"
cp -f "$OBJ/W7-display-window-probe" "$SYSROOT/usr/local/bin/W7-display-window-probe"
chmod 755 "$SYSROOT/usr/local/bin/W7-display-window-probe"

for p in usr/local/bin/SkyLightServer usr/local/bin/W7-display-window-probe \
         System/Library/PrivateFrameworks/SkyLight.framework/Versions/A/SkyLight; do
    [ -e "$SYSROOT/$p" ] || { echo "W7-build: FAIL missing $p" >&2; exit 1; }
    case "$(file -b "$SYSROOT/$p")" in
        *arm64*) printf 'W7-build: %s arm64 OK\n' "$p" ;;
        *) echo "W7-build: FAIL $p not arm64: $(file -b "$SYSROOT/$p")" >&2; exit 1 ;;
    esac
done
echo "W7-build: PASS"
