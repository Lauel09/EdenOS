#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# HB-phase4-desktop-gui-build.sh -- Build & promote Phase 4 Desktop GUI Basics:
#   - CoreServices/SkyLightServer (SkyLightServer + com.apple.WindowServer.plist)
#   - CoreServices/loginwindow (loginwindow + com.apple.loginwindow.plist)
#   - tools/tests/HB-phase4-desktop-gui-probe
# into ../build/sysroot-arm64 under ../coord/buildlock.
set -eu
export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
COORD=$(CDPATH= cd -- "$ROOT/../coord" && pwd -P)
SYSROOT=$BUILD/sysroot-arm64
OBJDIR=$BUILD/out/arm64-obj
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
LOCK="$COORD/buildlock"

[ -d "$SDK" ] || { echo "HB-phase4-desktop-gui-build: missing SDK $SDK" >&2; exit 2; }
[ -d "$SYSROOT" ] || { echo "HB-phase4-desktop-gui-build: missing sysroot $SYSROOT" >&2; exit 2; }
[ -x "$TC/usr/bin/clang" ] || { echo "HB-phase4-desktop-gui-build: missing toolchain clang" >&2; exit 2; }

mkdir -p "$COORD" "$OBJDIR/tools"
until mkdir "$LOCK" 2>/dev/null; do
    _o=$(awk '{print $2; exit}' "$LOCK/owner" 2>/dev/null || true)
    if [ -n "$_o" ] && ! kill -0 "$_o" 2>/dev/null; then
        rm -rf "$LOCK"
        continue
    fi
    sleep 2
done
printf 'HB-phase4-desktop-gui %s %s\n' "$$" "$(date)" > "$LOCK/owner"
trap 'rm -rf "$LOCK"' EXIT

_wrapdir="$OBJDIR/tools"
printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s/usr/bin/clang" --target=aarch64-apple-darwin "$@"\n' "$TC" > "$_wrapdir/clang-arm64"
printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s/usr/bin/clang++" --target=aarch64-apple-darwin "$@"\n' "$TC" > "$_wrapdir/clang++-arm64"
chmod +x "$_wrapdir/clang-arm64" "$_wrapdir/clang++-arm64"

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

set -- "$@" TARGET_ARCH=arm64 SYSROOT_DIR="$SYSROOT" RAVYN_SDKROOT="$SDK" \
    MAKEOBJDIRPREFIX="$OBJDIR" HOST_CC=/usr/bin/clang HOST_CXX=/usr/bin/clang++

export CC="$_wrapdir/clang-arm64" CXX="$_wrapdir/clang++-arm64"
export MAKEOBJDIRPREFIX="$OBJDIR"
export MAKESYSPATH="$ROOT/BSD/share/mk"
export SYSROOT_DIR="$SYSROOT" RAVYN_SDKROOT="$SDK" TARGET_ARCH=arm64
export HOST_CC=/usr/bin/clang HOST_CXX=/usr/bin/clang++
export CFLAGS="-Wno-incompatible-sysroot"
unset MACOSX_DEPLOYMENT_TARGET

echo "HB-phase4-desktop-gui-build: 1/3 bmake CoreServices/SkyLightServer"
bmake -C "$ROOT/CoreServices/SkyLightServer" "$@" -j4 all

echo "HB-phase4-desktop-gui-build: 2/3 bmake CoreServices/loginwindow"
bmake -C "$ROOT/CoreServices/loginwindow" "$@" -j4 all

echo "HB-phase4-desktop-gui-build: 3/3 compile HB-phase4-desktop-gui-probe"
mkdir -p "$SYSROOT/usr/local/bin"
"$_wrapdir/clang-arm64" -O2 -Wall -Wextra \
    --sysroot="$SDK" -mmacos-version-min=11.0 \
    -I"$ROOT/Frameworks" -Wno-nullability-completeness \
    -fuse-ld="$TC/usr/bin/ld64.lld" \
    -L"$SDK/usr/lib/system" \
    -F"$SYSROOT/System/Library/Frameworks" \
    -F"$SYSROOT/System/Library/PrivateFrameworks" \
    -o "$SYSROOT/usr/local/bin/HB-phase4-desktop-gui-probe" \
    "$ROOT/tools/tests/HB-phase4-desktop-gui-probe.c" \
    -framework SkyLight -framework IOSurface -framework CoreFoundation \
    -framework CoreGraphics -lSystem
chmod 755 "$SYSROOT/usr/local/bin/HB-phase4-desktop-gui-probe" \
          "$SYSROOT/usr/local/bin/SkyLightServer" \
          "$SYSROOT/usr/local/bin/loginwindow"

echo "HB-phase4-desktop-gui-build: verifying artifacts & SHAs"
for p in \
    usr/local/bin/SkyLightServer \
    System/Library/LaunchDaemons/com.apple.WindowServer.plist \
    usr/local/bin/loginwindow \
    System/Library/LaunchDaemons/com.apple.loginwindow.plist \
    usr/local/bin/HB-phase4-desktop-gui-probe; do
    [ -e "$SYSROOT/$p" ] || { echo "MISSING $SYSROOT/$p" >&2; exit 1; }
    sha=$(shasum -a 256 "$SYSROOT/$p" | awk '{print $1}')
    printf '  %s %s\n' "$p" "$sha"
done
echo "HB-phase4-desktop-gui-build: PASS"
