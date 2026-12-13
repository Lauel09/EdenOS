#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../../.." && pwd -P)
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
SYSROOT=${SYSROOT:-$BUILD/sysroot-arm64}
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
COORD=$ROOT/../coord
OUT=$ROOT/out/F14
[ -d "$SDK" ] || { echo "F14-build: SKIP no arm64 SDK at $SDK" >&2; exit 2; }
[ -x "$TC/usr/bin/clang" ] || { echo "F14-build: SKIP toolchain clang missing" >&2; exit 2; }
_deadline=$(( $(date +%s) + 900 ))
until mkdir "$COORD/buildlock" 2>/dev/null; do
    [ "$(date +%s)" -lt "$_deadline" ] || { echo "F14-build: FAIL buildlock busy >900s" >&2; exit 1; }
    sleep 2
done
printf 'F14 %s F14-build\n' "$$" > "$COORD/buildlock/owner"
trap 'rm -rf "$COORD/buildlock"' EXIT INT TERM
_wrapdir="$BUILD/out/arm64-obj/tools"
mkdir -p "$_wrapdir"
printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s/usr/bin/clang" --target=aarch64-apple-darwin "$@"\n' "$TC" > "$_wrapdir/clang-arm64"
printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s/usr/bin/clang++" --target=aarch64-apple-darwin "$@"\n' "$TC" > "$_wrapdir/clang++-arm64"
chmod +x "$_wrapdir/clang-arm64" "$_wrapdir/clang++-arm64"
export CC="$_wrapdir/clang-arm64" CXX="$_wrapdir/clang++-arm64"
export MAKEOBJDIRPREFIX="${MAKEOBJDIRPREFIX:-$BUILD/out/arm64-obj}"
export MAKESYSPATH="$ROOT/BSD/share/mk"
export SYSROOT_DIR="$SYSROOT"
export RAVYN_SDKROOT="$SDK"
export TARGET_ARCH=arm64
export HOST_CC=/usr/bin/clang HOST_CXX=/usr/bin/clang++
export CFLAGS="-Wno-incompatible-sysroot"
unset MACOSX_DEPLOYMENT_TARGET
command -v bison >/dev/null && export YACC="$(command -v bison) -y"
command -v flex >/dev/null && export LEX="$(command -v flex)"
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
    MAKEOBJDIRPREFIX=$MAKEOBJDIRPREFIX HOST_CC=/usr/bin/clang \
    HOST_CXX=/usr/bin/clang++
mkdir -p "$OUT"
OBJ=$MAKEOBJDIRPREFIX$ROOT/Frameworks
rm -rf "$OBJ/AppKit/AppKit.framework" "$OBJ/AppKit/libAppKit.a"
rm -f "$OBJ/CoreGraphics/CGLPixelSurface."* "$OBJ/CoreGraphics/libCoreGraphics.a"
rm -rf "$OBJ/CoreGraphics/CoreGraphics.framework"
rm -f "$OBJ/CoreText/libCoreText.a"; rm -rf "$OBJ/CoreText/CoreText.framework"
rm -f "$OBJ/ImageIO/libImageIO.a"; rm -rf "$OBJ/ImageIO/ImageIO.framework"
rm -f "$OBJ/ApplicationServices/libApplicationServices.a"
rm -rf "$OBJ/ApplicationServices/ApplicationServices.framework"
rm -f "$OBJ/Cocoa/libCocoa.a"; rm -rf "$OBJ/Cocoa/Cocoa.framework"
rm -f "$OBJ/OpenGL/libOpenGL.a"; rm -rf "$OBJ/OpenGL/OpenGL.framework"
AK="$OBJ/AppKit"
rm -f "$AK/libAppKit.a"
find "$AK" -name '*.o' -print0 | xargs -0 "$TC/usr/bin/llvm-ar" cq "$AK/libAppKit.a"
"$TC/usr/bin/llvm-ranlib" "$AK/libAppKit.a"
T="$OUT/AppKit.framework"
rm -rf "$T"
cp -Rf "$SYSROOT/System/Library/Frameworks/AppKit.framework" "$T"
for d in Headers PrivateHeaders Modules Resources; do cp -Rf "$T/Versions/A/$d" "$OUT/ak-$d"; done
rm -rf "$T/Versions/A" "$T/Versions/C" "$T/Versions/Current"
mkdir -p "$T/Versions/C"
for d in Headers PrivateHeaders Modules Resources; do cp -Rf "$OUT/ak-$d" "$T/Versions/C/$d"; rm -rf "$OUT/ak-$d"; done
ln -sfn C "$T/Versions/A"
ln -sfn C "$T/Versions/Current"
for d in Headers PrivateHeaders Modules Resources; do ln -sfn "Versions/C/$d" "$T/$d"; done
ln -sfn Versions/C/AppKit "$T/AppKit"
echo "F14-build: AppKit (relink existing objects)"
"$CC" -shared -dylib -pthread -o "$T/Versions/C/AppKit" \
    -Wl,-force_load,"$AK/libAppKit.a" \
    -Wl,-install_name,/System/Library/Frameworks/AppKit.framework/Versions/C/AppKit \
    -Wl,-current_version,2685.30.107 -Wl,-compatibility_version,45 \
    --sysroot="$SDK" -mmacos-version-min=10.15 \
    -F"$SYSROOT/System/Library/Frameworks" -framework Foundation -framework CoreFoundation \
    -framework CoreGraphics -framework CoreText -framework CoreData \
    -framework QuartzCore -framework OpenGL -framework Onyx2D \
    -lfontconfig -lxml2 "$SYSROOT/usr/lib/libiconv.2.dylib" "$SYSROOT/usr/lib/liblzma.5.dylib" -lz -lobjc -lSystem \
    -Wl,-U,_CGLChoosePixelFormat -Wl,-U,_CGLCreateContext -Wl,-U,_CGLDescribePixelFormat \
    -Wl,-U,_CGLFlushDrawable -Wl,-U,_CGLGetParameter -Wl,-U,_CGLLockContext \
    -Wl,-U,_CGLReleaseContext -Wl,-U,_CGLReleasePixelFormat -Wl,-U,_CGLSetCurrentContext \
    -Wl,-U,_CGLSetParameter -Wl,-U,_CGLUnlockContext -Wl,-U,_CGSOrderedWindowNumbers \
    --ld-path="$TC/usr/bin/ld64" || { echo "F14-build: FAIL AppKit relink" >&2; exit 1; }
for dir in "$SDK/System/Library/Frameworks" "$SYSROOT/System/Library/Frameworks"; do
    mkdir -p "$dir"
    rm -rf "$dir/AppKit.framework"
    cp -Rf "$T" "$dir/AppKit.framework"
done
for fw in CoreGraphics CoreText ImageIO OpenGL ApplicationServices Cocoa; do
    echo "F14-build: $fw"
    bmake -C "$ROOT/Frameworks/$fw" "$@" -j2 all || { echo "F14-build: FAIL $fw" >&2; exit 1; }
done
"$TC/usr/bin/clang" --target=aarch64-apple-darwin --sysroot="$SDK" \
    -mmacos-version-min=10.15 -O1 -x objective-c -Wno-deprecated-declarations -o "$OUT/offscreen-draw" \
    "$ROOT/tools/tests/offscreen-draw/offscreen.c" \
    -F"$SYSROOT/System/Library/Frameworks" -I"$ROOT/Frameworks" \
    -framework CoreGraphics -framework CoreText -framework ImageIO \
    -framework Foundation -framework CoreFoundation -lobjc \
    --ld-path="$TC/usr/bin/ld64" || { echo "F14-build: FAIL probe link" >&2; exit 1; }
"$TC/usr/bin/clang" --target=aarch64-apple-darwin --sysroot="$SDK" \
    -mmacos-version-min=10.15 -O1 -o "$OUT/offscreen-load" \
    "$ROOT/tools/tests/offscreen-draw/loadprobe.c" \
    --ld-path="$TC/usr/bin/ld64" || { echo "F14-build: FAIL loadprobe link" >&2; exit 1; }
mkdir -p "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share/offscreen-draw"
cp -f "$OUT/offscreen-draw" "$SYSROOT/usr/local/bin/offscreen-draw"
cp -f "$OUT/offscreen-load" "$SYSROOT/usr/local/bin/offscreen-load"
cp -f "$ROOT/tools/tests/offscreen-draw/offscreen.host.txt" \
    "$SYSROOT/usr/local/share/offscreen-draw/offscreen.host.txt"
cp -f "$ROOT/tools/tests/offscreen-draw/loadprobe.host.txt" \
    "$SYSROOT/usr/local/share/offscreen-draw/loadprobe.host.txt"
chmod 755 "$SYSROOT/usr/local/bin/offscreen-draw" "$SYSROOT/usr/local/bin/offscreen-load"
for f in \
  System/Library/Frameworks/CoreGraphics.framework/Versions/A/CoreGraphics \
  System/Library/Frameworks/CoreText.framework/Versions/A/CoreText \
  System/Library/Frameworks/ImageIO.framework/Versions/A/ImageIO \
  System/Library/Frameworks/OpenGL.framework/Versions/A/OpenGL \
  System/Library/Frameworks/AppKit.framework/Versions/C/AppKit \
  System/Library/Frameworks/ApplicationServices.framework/Versions/A/ApplicationServices \
  System/Library/Frameworks/Cocoa.framework/Versions/A/Cocoa \
  usr/local/bin/offscreen-draw usr/local/bin/offscreen-load \
  usr/local/share/offscreen-draw/offscreen.host.txt \
  usr/local/share/offscreen-draw/loadprobe.host.txt; do
    echo "F14-build: $f $(shasum -a 256 "$SYSROOT/$f" | cut -d' ' -f1)"
done
"$ROOT/tools/tests/offscreen-draw/check-versions.sh" "$(xcrun --show-sdk-path)" "$SYSROOT" || { echo "F14-build: FAIL check-versions" >&2; exit 1; }
echo "F14-build: PASS"
