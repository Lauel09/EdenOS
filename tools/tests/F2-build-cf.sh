#!/bin/bash
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
cd "$ROOT"
export TARGET_ARCH=arm64
export SYSROOT_DIR="$ROOT/../build/sysroot-arm64"
export RAVYN_SDKROOT="$ROOT/../build/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
export MAKEOBJDIRPREFIX="$ROOT/../build/out/arm64-obj"
VARS="ROOT_SOURCE_DIR ROOT_BINARY_DIR TARGET_ARCH RAVYN_SDKROOT SYSROOT_DIR TOOLS MACOS_VERSION_MIN SRCTOP OBJTOP MAKEOBJDIRPREFIX DEVEL"
export SUBDIR=""
for v in $VARS; do
    val=$(env -u SUBDIR bmake -V "$v" 2>/dev/null || true)
    [ -n "$val" ] && export "$v=$val"
done
unset SUBDIR

export TARGET_ARCH=arm64
export SYSROOT_DIR="$ROOT/../build/sysroot-arm64"
export RAVYN_SDKROOT="$ROOT/../build/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
export MAKEOBJDIRPREFIX="$ROOT/../build/out/arm64-obj"
if [ "$TARGET_ARCH" = "arm64" ] || [ "$TARGET_ARCH" = "aarch64" ]; then
    case "$SYSROOT_DIR" in *sysroot-arm64) ;; *) SYSROOT_DIR="$ROOT/../build/sysroot-arm64" ;; esac
fi
_wrapdir="$MAKEOBJDIRPREFIX/tools"
mkdir -p "$_wrapdir"
if [ ! -x "$_wrapdir/clang-arm64" ]; then
    printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s/usr/bin/clang" --target=aarch64-apple-darwin "$@"\n' "$ROOT/../build/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain" > "$_wrapdir/clang-arm64"
    printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s/usr/bin/clang++" --target=aarch64-apple-darwin "$@"\n' "$ROOT/../build/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain" > "$_wrapdir/clang++-arm64"
    chmod +x "$_wrapdir/clang-arm64" "$_wrapdir/clang++-arm64"
fi
export CC="$_wrapdir/clang-arm64"
export CXX="$_wrapdir/clang++-arm64"
export LD="$TOOLS/ld64"
export HOST_LD="$TOOLS/ld64"
if [ -d "$ROOT/../build/out/arm64-obj$ROOT/Frameworks/CoreFoundation" ]; then
    CFOBJ="$ROOT/../build/out/arm64-obj$ROOT/Frameworks/CoreFoundation"
else
    CFOBJ="$ROOT/../build$ROOT/Frameworks/CoreFoundation"
fi
SRC="$ROOT/Frameworks/CoreFoundation"
CRT="$ROOT/../build$ROOT/Libraries/llvm_target/compiler-rt/lib/ravynos/libclang_rt.osx.a"
if [ "$TARGET_ARCH" = "arm64" ] || [ "$TARGET_ARCH" = "aarch64" ]; then
    CRT="$RAVYN_SDKROOT/usr/lib/libclang_rt.osx.a"
fi
VERSION=$(sed -n 's/^VERSION=//p' "$SRC/MakefileVersion")
FW="$CFOBJ/CoreFoundation.framework/Versions/A/CoreFoundation"
echo "F2-CF: target=$TARGET_ARCH obj=$CFOBJ sysroot=$SYSROOT_DIR"
rm -f "$SRC/CFNumber.o" "$SRC/CFNumber.d" "$SRC/CFBridging.o" "$SRC/CFBridging.d"
cd "$SRC"
env -u SUBDIR bmake -m "$ROOT/BSD/share/mk" TARGET_ARCH=arm64 SYSROOT_DIR="$SYSROOT_DIR" RAVYN_SDKROOT="$RAVYN_SDKROOT" MAKEOBJDIRPREFIX="$MAKEOBJDIRPREFIX" CFNumber.o CFBridging.o
for o in CFNumber CFBridging; do
    if [ -f "$SRC/$o.o" ]; then
        cp -f "$SRC/$o.o" "$CFOBJ/$o.o"
        rm -f "$SRC/$o.o" "$SRC/$o.d"
    fi
done
"$CC" -arch "$TARGET_ARCH" -ObjC -DCF_BUILDING_CF -DDEPLOYMENT_TARGET_MACOSX \
  -DVERSION="$VERSION" --sysroot="$RAVYN_SDKROOT" \
  -mmacos-version-min="$MACOS_VERSION_MIN" \
  -c "$SRC/A8CFInit.c" -o "$CFOBJ/A8CFInit.o"
"$TOOLS/ar" r "$CFOBJ/libCoreFoundation.a" "$CFOBJ/CFNumber.o" "$CFOBJ/CFBridging.o" "$CFOBJ/A8CFInit.o"
"$TOOLS/ranlib" "$CFOBJ/libCoreFoundation.a" 2>/dev/null || true
echo "F2-CF: relinking with Foundation re-exports"
"$CC" -arch "$TARGET_ARCH" -shared -dylib -o "$FW" \
  -Wl,-force_load,"$CFOBJ/libCoreFoundation.a" \
  -fexceptions -Wl,-init,___CFInitialize \
  -Wl,-compatibility_version,150 -Wl,-current_version,"$VERSION" \
  -Wl,-alias_list,"$SRC/SymbolAliases" \
  -Wl,-sectcreate,__UNICODE,__csbitmaps,"$SRC/CFCharacterSetBitmaps.bitmap" \
  -Wl,-sectcreate,__UNICODE,__properties,"$SRC/CFUniCharPropertyDatabase.data" \
  -Wl,-sectcreate,__UNICODE,__data,"$SRC/CFUnicodeData-L.mapping" \
  -Wl,-segprot,__UNICODE,r,r \
  --sysroot="$RAVYN_SDKROOT" \
  -F"$RAVYN_SDKROOT/System/Library/Frameworks" -framework System \
  -L"$RAVYN_SDKROOT/usr/lib" -licucore -Xlinker -reexport-lobjc \
  -Wl,-reexported_symbols_list,"$SRC/A8ObjCClassReexports" \
  -framework Foundation "$CRT" \
  -mmacos-version-min="$MACOS_VERSION_MIN" \
  -Wl,-install_name,/System/Library/Frameworks/CoreFoundation.framework/Versions/A/CoreFoundation
echo "F2-CF: verifying"
"$TOOLS/nm" -m "$FW" | grep -E "external ___kCFBooleanTrue|external ___kCFBooleanFalse" || { echo "F2-CF: FAIL kCFBoolean storage not external"; exit 1; }
"$TOOLS/nm" -m "$FW" | grep -E "indirect\) external" | grep -E "NSConstantArray|NSArray0__struct|NSDefaultRunLoopMode|OBJC_EHTYPE" | head -8 || { echo "F2-CF: FAIL re-exports missing"; exit 1; }
"$TOOLS/otool" -L "$FW" | grep "reexport" | head -4
cp -f "$FW" "$RAVYN_SDKROOT/System/Library/Frameworks/CoreFoundation.framework/Versions/A/CoreFoundation"
cp -f "$FW" "$SYSROOT_DIR/System/Library/Frameworks/CoreFoundation.framework/Versions/A/CoreFoundation"
echo "F2-CF: OK"
