#!/bin/bash
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
if [ -d "$ROOT/../../build/Developer" ]; then
    BUILD=$(CDPATH= cd -- "$ROOT/../../build" && pwd -P)
else
    BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
fi
SDK="$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
SYSROOT="${SYSROOT_DIR:-$BUILD/sysroot-arm64}"
OBJDIR="${MAKEOBJDIRPREFIX:-$BUILD/out/arm64-obj}"
TOOLS="$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin"
export TARGET_ARCH=arm64
export SYSROOT_DIR="$SYSROOT"
export RAVYN_SDKROOT="$SDK"
export MAKEOBJDIRPREFIX="$OBJDIR"
export MAKESYSPATH="$ROOT/BSD/share/mk"
VARS="ROOT_SOURCE_DIR TARGET_ARCH MACOS_VERSION_MIN SRCTOP OBJTOP"
export SUBDIR=""
for v in $VARS; do
    val=$(env -u SUBDIR bmake -C "$ROOT" -V "$v" 2>/dev/null || true)
    [ -n "$val" ] && export "$v=$val"
done
unset SUBDIR
export TARGET_ARCH=arm64
export SYSROOT_DIR="$SYSROOT"
export RAVYN_SDKROOT="$SDK"
export MAKEOBJDIRPREFIX="$OBJDIR"
export TOOLS="$TOOLS"
export ROOT_BINARY_DIR="$BUILD"
export DEVEL="$BUILD/Developer/Platforms/ravynOS.platform/Developer"
_wrapdir="$MAKEOBJDIRPREFIX/tools"
mkdir -p "$_wrapdir"
printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s/clang" --target=aarch64-apple-darwin "$@"\n' "$TOOLS" > "$_wrapdir/clang-arm64"
printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s/clang++" --target=aarch64-apple-darwin "$@"\n' "$TOOLS" > "$_wrapdir/clang++-arm64"
chmod +x "$_wrapdir/clang-arm64" "$_wrapdir/clang++-arm64"
export CC="$_wrapdir/clang-arm64"
export CXX="$_wrapdir/clang++-arm64"
export LD="$TOOLS/ld64"
LOCK="$BUILD/../coord/buildlock"
deadline=$((SECONDS + 900))
until mkdir "$LOCK" 2>/dev/null; do
    if [ "$SECONDS" -ge "$deadline" ]; then
        echo "F15: FAIL buildlock busy >900s (owner: $(cat "$LOCK/owner" 2>/dev/null))"
        exit 1
    fi
    sleep 5
done
trap 'rm -rf "$LOCK"' EXIT
printf 'F15 %s F15-build\n' "$$" > "$LOCK/owner"
CFOBJ="$MAKEOBJDIRPREFIX$ROOT/Frameworks/CoreFoundation"
SRC="$ROOT/Frameworks/CoreFoundation"
CRT="$RAVYN_SDKROOT/usr/lib/libclang_rt.osx.a"
VERSION=$(sed -n 's/^VERSION=//p' "$SRC/MakefileVersion")
FW="$CFOBJ/CoreFoundation.framework/Versions/A/CoreFoundation"
echo "F15-CF: target=$TARGET_ARCH obj=$CFOBJ sysroot=$SYSROOT_DIR"
cd "$SRC"
rm -f "$CFOBJ/CFBase.o" "$CFOBJ/A8NSConstants.o" "$CFOBJ/CFBundle.o" "$CFOBJ/CFUtilities.o" "$CFOBJ/CFFileSecurity.o" "$CFOBJ/CFXPCBridge.o"
env -u SUBDIR bmake -m "$ROOT/BSD/share/mk" TARGET_ARCH=arm64 SYSROOT_DIR="$SYSROOT_DIR" RAVYN_SDKROOT="$RAVYN_SDKROOT" MAKEOBJDIRPREFIX="$MAKEOBJDIRPREFIX" TOOLS="$TOOLS" ROOT_BINARY_DIR="$BUILD" DEVEL="$DEVEL" CFBase.o A8NSConstants.o CFBundle.o CFUtilities.o CFFileSecurity.o CFXPCBridge.o
for o in CFBase A8NSConstants CFBundle CFUtilities CFFileSecurity CFXPCBridge; do
    if [ -f "$SRC/$o.o" ]; then
        cp -f "$SRC/$o.o" "$CFOBJ/$o.o"
        rm -f "$SRC/$o.o" "$SRC/$o.d"
    fi
done
echo "F15-CF: compiling shim"
"$TOOLS/clang" -arch "$TARGET_ARCH" -ObjC -DCF_BUILDING_CF -DDEPLOYMENT_TARGET_MACOSX \
  -DVERSION="$VERSION" --sysroot="$RAVYN_SDKROOT" -I"$SRC" \
  -mmacos-version-min="$MACOS_VERSION_MIN" \
  -c "$SRC/F15Shim.c" -o "$CFOBJ/F15Shim.o"
"$TOOLS/ar" r "$CFOBJ/libCoreFoundation.a" "$CFOBJ/CFBase.o" "$CFOBJ/A8NSConstants.o" "$CFOBJ/CFBundle.o" "$CFOBJ/CFUtilities.o" "$CFOBJ/CFFileSecurity.o" "$CFOBJ/CFXPCBridge.o" "$CFOBJ/F15Shim.o"
"$TOOLS/ranlib" "$CFOBJ/libCoreFoundation.a" 2>/dev/null || true
echo "F15-CF: relinking"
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
  -F"$SYSROOT_DIR/System/Library/Frameworks" -F"$RAVYN_SDKROOT/System/Library/Frameworks" -I"$ROOT/Frameworks" -framework System \
  -L"$RAVYN_SDKROOT/usr/lib" -licucore \
  -Wl,-reexported_symbols_list,"$SRC/A8ObjCClassReexports" \
  -framework Foundation -Xlinker -reexport-lobjc "$CRT" \
  -mmacos-version-min="$MACOS_VERSION_MIN" \
  -Wl,-install_name,/System/Library/Frameworks/CoreFoundation.framework/Versions/A/CoreFoundation
echo "F15-CF: verifying exports"
for s in _CFAllocatorAllocateTyped _CFAllocatorReallocateTyped _CFAllocatorAllocateBytes _CFAllocatorReallocateBytes _CFPreferencesAppValueIsForced _CFURLCopyResourcePropertyForKey _CFURLCopyResourcePropertiesForKeys _CFURLClearResourcePropertyCache _CFURLClearResourcePropertyCacheForKey __NSIsNSString __NSIsNSArray __NSIsNSDictionary __NSIsNSData __NSIsNSDate __NSIsNSNumber __NSIsNSSet __NSIsNSOrderedSet __NSIsNSURL __NSIsNSValue __NSIsNSTimeZone __NSIsNSAttributedString __NSIsNSObject __NSIsNSCFConstantString __NSIsNSIndexSet __CFMZEnabled __CFGetEUID _CFLogTest __CFLocaleCopyNumberingSystemForLocaleIdentifier __CFXPCCreateXPCObjectFromCFObject __CFXPCCreateCFObjectFromXPCObject __CFBundleCreateUnique __CFCopySupplementalVersionDictionary _CFFileSecurityGetMode _CFFileSecuritySetMode __CFPreferencesCopyValueWithContainer __CFPreferencesSetValueWithContainer __CFPreferencesSynchronizeWithContainer __CFPreferencesCopyAppValueWithContainer __CFPreferencesGetAppBooleanValueWithContainer __CFPreferencesSetAppValueWithContainer _NSURLThumbnailDictionaryKey _kCFURLFileSizeKey _kCFURLIsRegularFileKey _OBJC_CLASS_\$_NSCache _OBJC_CLASS_\$_NSOrderedSet _OBJC_CLASS_\$_NSMutableOrderedSet; do
    "$TOOLS/nm" -gU "$FW" | grep -qF "$s" || { echo "F15-CF: FAIL missing export $s"; exit 1; }
done
"$TOOLS/nm" -gU "$FW" | grep -q "_CFAllocatorAllocateTyped" || { echo "F15-CF: FAIL typed alloc missing"; exit 1; }
if [ "$SYSROOT" = "$BUILD/sysroot-arm64" ]; then
    cp -f "$FW" "$RAVYN_SDKROOT/System/Library/Frameworks/CoreFoundation.framework/Versions/A/CoreFoundation"
fi
cp -f "$FW" "$SYSROOT_DIR/System/Library/Frameworks/CoreFoundation.framework/Versions/A/CoreFoundation"
echo "F15-CF: OK sha=$(shasum -a 256 "$FW" | cut -d' ' -f1)"
echo "F15: building guest probes"
mkdir -p "$SYSROOT_DIR/usr/local/bin"
"$CC" -arch "$TARGET_ARCH" -O0 -w -Wno-incompatible-sysroot -o "$SYSROOT_DIR/usr/local/bin/f15-cf-probe" "$ROOT/tools/tests/f15-cf/probe.m" \
  --sysroot="$RAVYN_SDKROOT" -F"$SYSROOT_DIR/System/Library/Frameworks" -F"$RAVYN_SDKROOT/System/Library/Frameworks" -I"$ROOT/Frameworks" \
  "$SYSROOT_DIR/System/Library/Frameworks/CoreFoundation.framework/Versions/A/CoreFoundation" \
  -framework Foundation -mmacos-version-min="$MACOS_VERSION_MIN"
"$CC" -arch "$TARGET_ARCH" -O0 -w -Wno-incompatible-sysroot -o "$SYSROOT_DIR/usr/local/bin/f15-cf-linkprobe" "$ROOT/tools/tests/f15-cf/linkprobe.c" \
  --sysroot="$RAVYN_SDKROOT" -F"$SYSROOT_DIR/System/Library/Frameworks" -F"$RAVYN_SDKROOT/System/Library/Frameworks" -I"$ROOT/Frameworks" \
  -lobjc -mmacos-version-min="$MACOS_VERSION_MIN"
"$CC" -arch "$TARGET_ARCH" -O0 -w -Wno-incompatible-sysroot -o "$SYSROOT_DIR/usr/local/bin/f15-cf-xpcprobe" "$ROOT/tools/tests/f15-cf/xpcprobe.m" \
  --sysroot="$RAVYN_SDKROOT" -F"$SYSROOT_DIR/System/Library/Frameworks" -F"$RAVYN_SDKROOT/System/Library/Frameworks" -I"$ROOT/Frameworks" \
  "$SYSROOT_DIR/System/Library/Frameworks/CoreFoundation.framework/Versions/A/CoreFoundation" \
  -mmacos-version-min="$MACOS_VERSION_MIN"
"$CC" -arch "$TARGET_ARCH" -O0 -w -Wno-incompatible-sysroot -o "$SYSROOT_DIR/usr/local/bin/f15-cf-errprobe" "$ROOT/tools/tests/f15-cf/errprobe.m" \
  --sysroot="$RAVYN_SDKROOT" -F"$SYSROOT_DIR/System/Library/Frameworks" -F"$RAVYN_SDKROOT/System/Library/Frameworks" -I"$ROOT/Frameworks" \
  "$SYSROOT_DIR/System/Library/Frameworks/CoreFoundation.framework/Versions/A/CoreFoundation" \
  -framework Foundation -mmacos-version-min="$MACOS_VERSION_MIN"
chmod +x "$SYSROOT_DIR/usr/local/bin/f15-cf-probe" "$SYSROOT_DIR/usr/local/bin/f15-cf-linkprobe" "$SYSROOT_DIR/usr/local/bin/f15-cf-xpcprobe" "$SYSROOT_DIR/usr/local/bin/f15-cf-errprobe"
shasum -a 256 "$SYSROOT_DIR/usr/local/bin/f15-cf-probe" "$SYSROOT_DIR/usr/local/bin/f15-cf-linkprobe" "$SYSROOT_DIR/usr/local/bin/f15-cf-xpcprobe" "$SYSROOT_DIR/usr/local/bin/f15-cf-errprobe"
echo "F15-BUILD: DONE"
