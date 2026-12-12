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
    val=$(env -u SUBDIR bmake -C "$ROOT" -V "$v" 2>/dev/null || true)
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

LOCK="$ROOT/../coord/buildlock"
deadline=$((SECONDS + 900))
until mkdir "$LOCK" 2>/dev/null; do
    if [ "$SECONDS" -ge "$deadline" ]; then
        echo "F7: FAIL buildlock busy >900s (owner: $(cat "$LOCK/owner" 2>/dev/null))"
        exit 1
    fi
    sleep 5
done
trap 'rm -rf "$LOCK"' EXIT
printf 'F7 %s F7-build\n' "$$" > "$LOCK/owner"

build_cf() {
    CFOBJ="$MAKEOBJDIRPREFIX$ROOT/Frameworks/CoreFoundation"
    SRC="$ROOT/Frameworks/CoreFoundation"
    CRT="$RAVYN_SDKROOT/usr/lib/libclang_rt.osx.a"
    VERSION=$(sed -n 's/^VERSION=//p' "$SRC/MakefileVersion")
    FW="$CFOBJ/CoreFoundation.framework/Versions/A/CoreFoundation"
    echo "F7-CF: target=$TARGET_ARCH obj=$CFOBJ sysroot=$SYSROOT_DIR"
    cd "$SRC"
    env -u SUBDIR bmake -m "$ROOT/BSD/share/mk" TARGET_ARCH=arm64 SYSROOT_DIR="$SYSROOT_DIR" RAVYN_SDKROOT="$RAVYN_SDKROOT" MAKEOBJDIRPREFIX="$MAKEOBJDIRPREFIX" CFBridging.o A8NSConstants.o
    for o in CFBridging A8NSConstants; do
        if [ -f "$SRC/$o.o" ]; then
            cp -f "$SRC/$o.o" "$CFOBJ/$o.o"
            rm -f "$SRC/$o.o" "$SRC/$o.d"
        fi
    done
    "$TOOLS/ar" r "$CFOBJ/libCoreFoundation.a" "$CFOBJ/CFBridging.o" "$CFOBJ/A8NSConstants.o"
    "$TOOLS/ranlib" "$CFOBJ/libCoreFoundation.a" 2>/dev/null || true
    echo "F7-CF: relinking"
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
      -L"$RAVYN_SDKROOT/usr/lib" -licucore \
      -Wl,-reexported_symbols_list,"$SRC/A8ObjCClassReexports" \
      -framework Foundation -Xlinker -reexport-lobjc "$CRT" \
      -mmacos-version-min="$MACOS_VERSION_MIN" \
      -Wl,-install_name,/System/Library/Frameworks/CoreFoundation.framework/Versions/A/CoreFoundation
    echo "F7-CF: verifying"
    "$TOOLS/nm" -m "$FW" | grep -E "external ___kCFBooleanTrue|external ___kCFBooleanFalse" >/dev/null || { echo "F7-CF: FAIL kCFBoolean storage not external"; exit 1; }
    "$TOOLS/otool" -l "$FW" | grep -A2 LC_REEXPORT_DYLIB | grep -q libobjc || { echo "F7-CF: FAIL libobjc not reexported"; exit 1; }
    "$TOOLS/nm" -gU "$FW" | grep -q "_NSDefaultRunLoopMode" || { echo "F7-CF: FAIL NSDefaultRunLoopMode not exported"; exit 1; }
    cp -f "$FW" "$RAVYN_SDKROOT/System/Library/Frameworks/CoreFoundation.framework/Versions/A/CoreFoundation"
    cp -f "$FW" "$SYSROOT_DIR/System/Library/Frameworks/CoreFoundation.framework/Versions/A/CoreFoundation"
    echo "F7-CF: OK sha=$(shasum -a 256 "$FW" | cut -d' ' -f1)"
}

build_foundation() {
    FOBJ="$MAKEOBJDIRPREFIX$ROOT/Frameworks/Foundation"
    SRC="$ROOT/Frameworks/Foundation"
    FW="$FOBJ/Foundation.framework/Versions/C/Foundation"
    echo "F7-FOUNDATION: target=$TARGET_ARCH obj=$FOBJ sysroot=$SYSROOT_DIR"
    cd "$SRC"
    env -u SUBDIR bmake -m "$ROOT/BSD/share/mk" -j4 TARGET_ARCH=arm64 SYSROOT_DIR="$SYSROOT_DIR" RAVYN_SDKROOT="$RAVYN_SDKROOT" MAKEOBJDIRPREFIX="$MAKEOBJDIRPREFIX" libFoundation.a
    echo "F7-FOUNDATION: relinking"
    "$CC" -arch "$TARGET_ARCH" -shared -dylib -o "$FW" \
      -Wl,-force_load,"$FOBJ/libFoundation.a" \
      --sysroot="$RAVYN_SDKROOT" \
      -Wl,-current_version,1677.104.0 -Wl,-compatibility_version,300.0.0 \
      -Xlinker -reexport-lobjc \
      -F"$RAVYN_SDKROOT/System/Library/Frameworks" \
      -Wl,-reexport_framework,CoreFoundation -lSystem -licucore \
      -mmacos-version-min="$MACOS_VERSION_MIN" \
      -Wl,-install_name,/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation
    echo "F7-FOUNDATION: verifying"
    if [ "$("$TOOLS/otool" -l "$FW" | grep -c LC_REEXPORT_DYLIB)" != "2" ]; then echo "F7-FOUNDATION: FAIL reexport count"; exit 1; fi
    if "$TOOLS/nm" -gU "$FW" | grep -q "_NSDefaultRunLoopMode"; then echo "F7-FOUNDATION: FAIL duplicate NSDefaultRunLoopMode"; exit 1; fi
    cp -f "$FW" "$RAVYN_SDKROOT/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation"
    cp -f "$FW" "$SYSROOT_DIR/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation"
    echo "F7-FOUNDATION: OK sha=$(shasum -a 256 "$FW" | cut -d' ' -f1)"
}

build_cf
build_foundation
echo "F7-BUILD: DONE"
