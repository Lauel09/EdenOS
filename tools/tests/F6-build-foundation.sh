#!/bin/bash
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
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
if [ -d "$ROOT/../build/out/arm64-obj$ROOT/Frameworks/Foundation" ]; then
    OBJ="$ROOT/../build/out/arm64-obj$ROOT/Frameworks/Foundation"
else
    OBJ="$ROOT/../build$ROOT/Frameworks/Foundation"
fi
OBJS="NSJSONSerialization.o NSRegularExpression.o NSTextCheckingResult.o NSUserDefaults/NSUserDefaults.o NSCoder.o NSKeyedArchiving/NSKeyedArchiver.o NSKeyedArchiving/NSKeyedUnarchiver.o NSDate/NSDate.o NSDate/NSDateFormatter.o platform_posix/NSFileManager_posix.o NSNumber/NSNumber_BOOL.o platform_posix/NSPersistantDomain_posix.o"
HEADERS="Foundation.h NSJSONSerialization.h NSRegularExpression.h NSTextCheckingResult.h NSUserDefaults.h NSCoder.h NSKeyedArchiver.h NSKeyedUnarchiver.h FoundationErrors.h"
echo "F6-FOUNDATION: target=$TARGET_ARCH obj=$OBJ sysroot=$SYSROOT_DIR"
for o in $OBJS; do rm -f "$ROOT/Frameworks/Foundation/$o" "$ROOT/Frameworks/Foundation/${o%.o}.d"; done
cd "$ROOT/Frameworks/Foundation"
env -u SUBDIR bmake -m "$ROOT/BSD/share/mk" TARGET_ARCH=arm64 SYSROOT_DIR="$SYSROOT_DIR" RAVYN_SDKROOT="$RAVYN_SDKROOT" MAKEOBJDIRPREFIX="$MAKEOBJDIRPREFIX" $OBJS
for o in $OBJS; do
    if [ -f "$ROOT/Frameworks/Foundation/$o" ]; then
        mkdir -p "$OBJ/$(dirname "$o")"
        cp -f "$ROOT/Frameworks/Foundation/$o" "$OBJ/$o"
        rm -f "$ROOT/Frameworks/Foundation/$o" "$ROOT/Frameworks/Foundation/${o%.o}.d"
    fi
done
"$TOOLS/ar" r "$OBJ/libFoundation.a" $(for o in $OBJS; do printf '%s ' "$OBJ/$o"; done)
"$TOOLS/ranlib" "$OBJ/libFoundation.a" 2>/dev/null || true
FW="$OBJ/Foundation.framework/Versions/C/Foundation"
echo "F6-FOUNDATION: relinking"
"$CC" -arch "$TARGET_ARCH" -shared -dylib -o "$FW" \
  -Wl,-force_load,"$OBJ/libFoundation.a" \
  --sysroot="$RAVYN_SDKROOT" \
  -Wl,-current_version,1677.104.0 -Wl,-compatibility_version,300.0.0 \
  -Xlinker -reexport-lobjc \
  -F"$RAVYN_SDKROOT/System/Library/Frameworks" \
  -Wl,-reexport_framework,CoreFoundation -lSystem -licucore \
  -mmacos-version-min="$MACOS_VERSION_MIN" \
  -Wl,-install_name,/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation
for h in $HEADERS; do
    cp -f "$ROOT/Frameworks/Foundation/Headers/Foundation/$h" "$OBJ/Foundation.framework/Versions/C/Headers/$h"
    cp -f "$ROOT/Frameworks/Foundation/Headers/Foundation/$h" "$RAVYN_SDKROOT/System/Library/Frameworks/Foundation.framework/Versions/C/Headers/$h" 2>/dev/null || true
    cp -f "$ROOT/Frameworks/Foundation/Headers/Foundation/$h" "$SYSROOT_DIR/System/Library/Frameworks/Foundation.framework/Versions/C/Headers/$h" 2>/dev/null || true
done
cp -f "$FW" "$RAVYN_SDKROOT/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation"
cp -f "$FW" "$SYSROOT_DIR/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation"
echo "F6-FOUNDATION: OK sha=$(shasum -a 256 "$FW" | cut -d' ' -f1)"
