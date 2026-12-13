#!/bin/bash
set -eu
ROOT=/Users/solus/Documents/eden/eden-os
cd "$ROOT"
export TARGET_ARCH=arm64
export SYSROOT_DIR="$ROOT/../build/sysroot-arm64"
export RAVYN_SDKROOT="$ROOT/../build/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
export MAKEOBJDIRPREFIX="$ROOT/../build/out/arm64-obj"
VARS="ROOT_SOURCE_DIR ROOT_BINARY_DIR TARGET_ARCH RAVYN_SDKROOT SYSROOT_DIR TOOLS MACOS_VERSION_MIN SRCTOP OBJTOP MAKEOBJDIRPREFIX"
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
OBJ="$MAKEOBJDIRPREFIX$ROOT/Frameworks/Foundation"
OBJS="NSNumber/NSNumber.o NSNumber/NSNumber_BOOL.o NSNumber/NSNumber_BOOL_const.o NSNumber/NSConstantIntegerNumber.o NSNumber/NSConstantDoubleNumber.o NSNumber/NSConstantFloatNumber.o NSDecimal/NSDecimalNumber.o NSArray/NSArray.o NSArray/NSConstantArray.o NSDictionary/NSConstantDictionary.o NSDictionary/NSDictionary.o NSData/NSData.o NSBundle.o NSCharacterSet/NSCharacterSet.o NSCharacterSet/NSCharacterSet_bitmap.o NSSet/NSSet.o NSUUID.o NSProcessInfo.o NSURL/NSURL.o NSRunLoop/NSRunLoop.o NSString/NSCFString.o NSString/NSString.o NSPropertyList/NSPropertyList.o NSCFTypeClasses.o NSBlocks.o NSString/NSPathUtilities.o"
echo "F2-FOUNDATION2: target=$TARGET_ARCH obj=$OBJ sysroot=$SYSROOT_DIR"
for o in $OBJS; do rm -f "$ROOT/Frameworks/Foundation/$o" "$ROOT/Frameworks/Foundation/${o%.o}.d"; done
cd "$ROOT/Frameworks/Foundation"
env -u SUBDIR bmake -m "$ROOT/BSD/share/mk" TARGET_ARCH=arm64 SYSROOT_DIR="$SYSROOT_DIR" RAVYN_SDKROOT="$RAVYN_SDKROOT" MAKEOBJDIRPREFIX="$MAKEOBJDIRPREFIX" $OBJS
for o in $OBJS; do
    if [ -f "$ROOT/Frameworks/Foundation/$o" ]; then
        cp -f "$ROOT/Frameworks/Foundation/$o" "$OBJ/$o"
        rm -f "$ROOT/Frameworks/Foundation/$o" "$ROOT/Frameworks/Foundation/${o%.o}.d"
    fi
done
for o in $OBJS; do "$TOOLS/ar" r "$OBJ/libFoundation.a" "$OBJ/$o"; done
"$TOOLS/ranlib" "$OBJ/libFoundation.a" 2>/dev/null || true
FWDIR="$OBJ/Foundation.framework/Versions/C"
FW="$FWDIR/Foundation"
echo "F2-FOUNDATION2: relinking"
"$CC" -arch "$TARGET_ARCH" -shared -dylib -o "$FW" \
  -Wl,-force_load,"$OBJ/libFoundation.a" \
  --sysroot="$RAVYN_SDKROOT" \
  -Wl,-current_version,1677.104.0 -Wl,-compatibility_version,300.0.0 \
  -Xlinker -reexport-lobjc \
  -F"$RAVYN_SDKROOT/System/Library/Frameworks" \
  -Wl,-reexport_framework,CoreFoundation -lSystem -licucore \
  -mmacos-version-min="$MACOS_VERSION_MIN" \
  -Wl,-install_name,/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation
mkdir -p "$FWDIR/Resources" "$FWDIR/Headers"
cp -f "$ROOT/Frameworks/Foundation/Info.plist" "$FWDIR/Resources/Info.plist"
cp -f "$ROOT"/Frameworks/Foundation/NSCharacterSet/*.bitmap "$FWDIR/Resources/" 2>/dev/null || true
for h in NSUUID.h Foundation.h NSObject.h NSProcessInfo.h NSString.h NSRunLoop.h NSDictionary.h NSPropertyList.h; do
    cp -f "$ROOT/Frameworks/Foundation/Headers/Foundation/$h" "$FWDIR/Headers/" 2>/dev/null || true
done
cp -f "$FW" "$RAVYN_SDKROOT/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation"
cp -f "$FW" "$SYSROOT_DIR/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation"
for h in NSUUID.h Foundation.h NSObject.h NSProcessInfo.h NSString.h NSRunLoop.h NSDictionary.h NSPropertyList.h; do
    cp -f "$ROOT/Frameworks/Foundation/Headers/Foundation/$h" "$RAVYN_SDKROOT/System/Library/Frameworks/Foundation.framework/Versions/C/Headers/" 2>/dev/null || true
    cp -f "$ROOT/Frameworks/Foundation/Headers/Foundation/$h" "$SYSROOT_DIR/System/Library/Frameworks/Foundation.framework/Versions/C/Headers/" 2>/dev/null || true
done
SDKRES="$SYSROOT_DIR/System/Library/Frameworks/Foundation.framework/Versions/C/Resources"
mkdir -p "$SDKRES"
cp -f "$ROOT/Frameworks/Foundation/Info.plist" "$SDKRES/Info.plist"
cp -f "$ROOT"/Frameworks/Foundation/NSCharacterSet/*.bitmap "$SDKRES/" 2>/dev/null || true
echo "F2-FOUNDATION2: verifying"
"$TOOLS/nm" "$FW" | grep -E "_OBJC_CLASS_.*__NSCFConstantString|_OBJC_CLASS_.*NSConstantIntegerNumber|_OBJC_CLASS_.*NSConstantArray|_OBJC_CLASS_.*NSUUID" | head -6 || true
if "$TOOLS/nm" "$FW" | grep -q "S _kCFBooleanTrue"; then echo "F2-FOUNDATION2: FAIL duplicate kCFBooleanTrue"; exit 1; fi
echo "F2-FOUNDATION2: OK"
"$TOOLS/file" "$FW" 2>/dev/null || true
