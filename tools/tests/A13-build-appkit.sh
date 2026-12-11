#!/bin/sh
# A13: rebuild AppKit.framework (arm64) with NSWindow.m shm-path fix and stage
# to sysroot-arm64 + SDK. Depends on already-staged OpenGL/CoreText/CoreData/
# QuartzCore/CoreGraphics/Foundation frameworks. Takes coord/buildlock (bounded
# 600s), -j2. Usage: tools/tests/A13-build-appkit.sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
SYSROOT=$BUILD/sysroot-arm64
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
COORD=$ROOT/../coord
cd "$ROOT" || exit 1

[ -d "$SDK" ] || { echo "A13-build-appkit: SKIP no arm64 SDK at $SDK" >&2; exit 2; }
[ -x "$TC/usr/bin/clang" ] || { echo "A13-build-appkit: SKIP toolchain clang missing" >&2; exit 2; }

_deadline=$(( $(date +%s) + 600 ))
until mkdir "$COORD/buildlock" 2>/dev/null; do
    [ "$(date +%s)" -lt "$_deadline" ] || { echo "A13-build-appkit: FAIL buildlock busy >600s" >&2; exit 1; }
    sleep 2
done
printf 'A13 %s A13-build-appkit\n' "$$" > "$COORD/buildlock/owner"
trap 'rm -rf "$COORD/buildlock"' EXIT INT TERM

_wrapdir="$BUILD/out/arm64-obj/tools"
mkdir -p "$_wrapdir"
printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s/usr/bin/clang" --target=aarch64-apple-darwin "$@"\n' "$TC" > "$_wrapdir/clang-arm64"
printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s/usr/bin/clang++" --target=aarch64-apple-darwin "$@"\n' "$TC" > "$_wrapdir/clang++-arm64"
chmod +x "$_wrapdir/clang-arm64" "$_wrapdir/clang++-arm64"
export CC="$_wrapdir/clang-arm64" CXX="$_wrapdir/clang++-arm64"
export MAKEOBJDIRPREFIX="$BUILD/out/arm64-obj"
export MAKESYSPATH="$ROOT/BSD/share/mk"
export SYSROOT_DIR="$SYSROOT"
export RAVYN_SDKROOT="$SDK"
export TARGET_ARCH=arm64
export HOST_CC=/usr/bin/clang HOST_CXX=/usr/bin/clang++
export CFLAGS="-Wno-incompatible-sysroot"
unset MACOSX_DEPLOYMENT_TARGET
command -v bison >/dev/null && export YACC="$(command -v bison) -y"
command -v flex >/dev/null && export LEX="$(command -v flex)"

echo "A13-build-appkit: Drop stale NSWindow.o so bmake recompiles it"
OBJDIR="$BUILD/out/arm64-obj$ROOT/Frameworks/AppKit"
find "$OBJDIR" -name 'NSWindow.o' -delete 2>/dev/null || true
rm -f "$OBJDIR/libAppKit.a" 2>/dev/null || true

echo "A13-build-appkit: bmake Frameworks/AppKit (arm64)"
bmake -m "$ROOT/BSD/share/mk" -C "$ROOT/Frameworks/AppKit" -j2 all || {
    echo "A13-build-appkit: FAIL bmake AppKit" >&2
    exit 1
}

AB=$SYSROOT/System/Library/Frameworks/AppKit.framework/Versions/A/AppKit
[ -f "$AB" ] || { echo "A13-build-appkit: FAIL not staged" >&2; exit 1; }
strings "$AB" | grep -q sNextWindowNumber || { echo "A13-build-appkit: FAIL sNextWindowNumber not in binary" >&2; exit 1; }
echo "A13-build-appkit: PASS $(stat -f%z "$AB")B sNextWindowNumber present"
