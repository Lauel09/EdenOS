#!/bin/bash
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
if [ -d "$ROOT/../build/Developer" ]; then
    BASE=$(CDPATH= cd -- "$ROOT/.." && pwd -P)
elif [ -d "$ROOT/../../build/Developer" ]; then
    BASE=$(CDPATH= cd -- "$ROOT/../.." && pwd -P)
else
    BASE=$(CDPATH= cd -- "$ROOT/../.." && pwd -P)
fi
BUILD="$BASE/build"
SDK="$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
case "$ROOT" in
    */wt/*)
        _lane=${ROOT##*/}
        SYSROOT="${SYSROOT_DIR:-$BUILD/sysroot-$_lane}"
        _obj="${MAKEOBJDIRPREFIX:-$BUILD/out/arm64-obj-$_lane}"
        ;;
    *)
        SYSROOT="${SYSROOT_DIR:-$BUILD/sysroot-arm64}"
        _obj="${MAKEOBJDIRPREFIX:-$BUILD/out/arm64-obj}"
        ;;
esac
TOOLS="$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin"
export TOOLS
export TARGET_ARCH=arm64
export SYSROOT_DIR="$SYSROOT"
export RAVYN_SDKROOT="$SDK"
export MAKEOBJDIRPREFIX="$_obj"
export MAKESYSPATH="$ROOT/BSD/share/mk"
VARS="ROOT_SOURCE_DIR ROOT_BINARY_DIR TARGET_ARCH RAVYN_SDKROOT MACOS_VERSION_MIN SRCTOP OBJTOP DEVEL"
export SUBDIR=""
for v in $VARS; do
    val=$(env -u SUBDIR bmake -C "$ROOT" -V "$v" 2>/dev/null || true)
    [ -n "$val" ] && export "$v=$val"
done
unset SUBDIR
export TARGET_ARCH=arm64
export SYSROOT_DIR="$SYSROOT"
export RAVYN_SDKROOT="$SDK"
export MAKEOBJDIRPREFIX="$_obj"
_wrapdir="$MAKEOBJDIRPREFIX/tools"
mkdir -p "$_wrapdir"
printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s/clang" --target=aarch64-apple-darwin "$@"\n' "$TOOLS" > "$_wrapdir/clang-arm64"
printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s/clang++" --target=aarch64-apple-darwin "$@"\n' "$TOOLS" > "$_wrapdir/clang++-arm64"
chmod +x "$_wrapdir/clang-arm64" "$_wrapdir/clang++-arm64"
export CC="$_wrapdir/clang-arm64"
export CXX="$_wrapdir/clang++-arm64"
export LD="$TOOLS/ld64"
LOCK="$BASE/coord/buildlock"
deadline=$((SECONDS + 1200))
until mkdir "$LOCK" 2>/dev/null; do
    if [ "$SECONDS" -ge "$deadline" ]; then
        echo "F16: FAIL buildlock busy >1200s (owner: $(cat "$LOCK/owner" 2>/dev/null))"
        exit 1
    fi
    sleep 5
done
trap 'rm -rf "$LOCK"' EXIT
printf 'F16 %s F16-build\n' "$$" > "$LOCK/owner"
if [ "${F16_REBUILD_KC:-0}" = 1 ]; then
    echo "F16: kernelcache regen"
    sh "$ROOT/tools/tests/B1-kc.sh" "$SYSROOT"
fi
echo "F16: building daemons"
mkdir -p "$SYSROOT/usr/sbin" "$SYSROOT/System/Library/LaunchDaemons" "$SYSROOT/System/Library/LaunchAgents"
"$CC" -arch arm64 -O2 -std=c11 -Wall -fblocks --sysroot="$SDK" -mmacos-version-min="$MACOS_VERSION_MIN" \
  -o "$SYSROOT/usr/sbin/cfprefsd" \
  "$ROOT/CoreServices/cfprefsd/bplist.c" "$ROOT/CoreServices/cfprefsd/store.c" "$ROOT/CoreServices/cfprefsd/main.c"
"$CC" -arch arm64 -O2 -std=c11 -Wall -fblocks --sysroot="$SDK" -mmacos-version-min="$MACOS_VERSION_MIN" \
  -o "$SYSROOT/usr/sbin/distnoted" \
  "$ROOT/CoreServices/distnoted/broker.c" "$ROOT/CoreServices/distnoted/main.c" -lpthread
chmod +x "$SYSROOT/usr/sbin/cfprefsd" "$SYSROOT/usr/sbin/distnoted"
cp -f "$ROOT/CoreServices/cfprefsd/com.apple.cfprefsd.xpc.daemon.plist" "$SYSROOT/System/Library/LaunchDaemons/"
cp -f "$ROOT/CoreServices/cfprefsd/com.apple.cfprefsd.xpc.agent.plist" "$SYSROOT/System/Library/LaunchAgents/"
cp -f "$ROOT/CoreServices/distnoted/com.apple.distnoted.xpc.daemon.plist" "$SYSROOT/System/Library/LaunchDaemons/"
if [ -f "$ROOT/out/F16/diag-agent.plist" ]; then
  cp -f "$ROOT/out/F16/diag-agent.plist" "$SYSROOT/System/Library/LaunchAgents/com.apple.distnoted.xpc.agent.plist"
else
  cp -f "$ROOT/CoreServices/distnoted/com.apple.distnoted.xpc.agent.plist" "$SYSROOT/System/Library/LaunchAgents/"
fi
echo "F16: daemons staged"
CFOBJ="$MAKEOBJDIRPREFIX$ROOT/Frameworks/CoreFoundation"
SRC="$ROOT/Frameworks/CoreFoundation"
CRT="$SDK/usr/lib/libclang_rt.osx.a"
VERSION=$(sed -n 's/^VERSION=//p' "$SRC/MakefileVersion")
FW="$CFOBJ/CoreFoundation.framework/Versions/A/CoreFoundation"
mkdir -p "$(dirname "$FW")"
echo "F16-CF: target=$TARGET_ARCH obj=$CFOBJ sysroot=$SYSROOT_DIR"
cd "$SRC"
if [ ! -f "$CFOBJ/libCoreFoundation.a" ] || [ "$(ar t "$CFOBJ/libCoreFoundation.a" 2>/dev/null | wc -l)" -lt 80 ]; then
    echo "F16-CF: archive incomplete, building libCoreFoundation.a"
    env -u SUBDIR bmake -m "$ROOT/BSD/share/mk" -j2 TARGET_ARCH=arm64 SYSROOT_DIR="$SYSROOT_DIR" RAVYN_SDKROOT="$RAVYN_SDKROOT" MAKEOBJDIRPREFIX="$MAKEOBJDIRPREFIX" libCoreFoundation.a || { echo "F16-CF: FAIL archive build"; exit 1; }
fi
rm -f "$CFOBJ/A8CFNotificationCenter.o" "$SRC/A8CFNotificationCenter.o" "$SRC/A8CFNotificationCenter.d"
env -u SUBDIR bmake -m "$ROOT/BSD/share/mk" TARGET_ARCH=arm64 SYSROOT_DIR="$SYSROOT_DIR" RAVYN_SDKROOT="$RAVYN_SDKROOT" MAKEOBJDIRPREFIX="$MAKEOBJDIRPREFIX" A8CFNotificationCenter.o
if [ -f "$SRC/A8CFNotificationCenter.o" ]; then
    cp -f "$SRC/A8CFNotificationCenter.o" "$CFOBJ/A8CFNotificationCenter.o"
    rm -f "$SRC/A8CFNotificationCenter.o" "$SRC/A8CFNotificationCenter.d"
fi
if ! file "$CFOBJ/A8CFNotificationCenter.o" | grep -q 'arm64'; then
    echo "F16-CF: A8 object not arm64 on first try, retrying"
    rm -f "$CFOBJ/A8CFNotificationCenter.o" "$SRC/A8CFNotificationCenter.o" "$SRC/A8CFNotificationCenter.d"
    env -u SUBDIR bmake -m "$ROOT/BSD/share/mk" TARGET_ARCH=arm64 SYSROOT_DIR="$SYSROOT_DIR" RAVYN_SDKROOT="$RAVYN_SDKROOT" MAKEOBJDIRPREFIX="$MAKEOBJDIRPREFIX" A8CFNotificationCenter.o
    if [ -f "$SRC/A8CFNotificationCenter.o" ]; then
        cp -f "$SRC/A8CFNotificationCenter.o" "$CFOBJ/A8CFNotificationCenter.o"
        rm -f "$SRC/A8CFNotificationCenter.o" "$SRC/A8CFNotificationCenter.d"
    fi
    file "$CFOBJ/A8CFNotificationCenter.o" | grep -q 'arm64' || { echo "F16-CF: FAIL A8 object not arm64"; exit 1; }
fi
echo "F16-CF: compiling dist client"
"$TOOLS/clang" -arch "$TARGET_ARCH" -ObjC -DCF_BUILDING_CF -DDEPLOYMENT_TARGET_MACOSX \
  -DVERSION="$VERSION" --sysroot="$RAVYN_SDKROOT" -I"$SRC" \
  -mmacos-version-min="$MACOS_VERSION_MIN" \
  -c "$SRC/F16CFDistClient.c" -o "$CFOBJ/F16CFDistClient.o"
"$TOOLS/ar" r "$CFOBJ/libCoreFoundation.a" "$CFOBJ/A8CFNotificationCenter.o" "$CFOBJ/F16CFDistClient.o"
"$TOOLS/ranlib" "$CFOBJ/libCoreFoundation.a" 2>/dev/null || true
echo "F16-CF: relinking"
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
echo "F16-CF: verifying exports"
for s in _F16CFDistAddObserver _F16CFDistPost _F16CFDistRemoveObserver _CFNotificationCenterGetDistributedCenter _CFPreferencesAppSynchronize; do
    "$TOOLS/nm" -gU "$FW" | grep -qF "$s" || { echo "F16-CF: FAIL missing export $s"; exit 1; }
done
cp -f "$FW" "$RAVYN_SDKROOT/System/Library/Frameworks/CoreFoundation.framework/Versions/A/CoreFoundation"
cp -f "$FW" "$SYSROOT_DIR/System/Library/Frameworks/CoreFoundation.framework/Versions/A/CoreFoundation"
echo "F16-CF: OK sha=$(shasum -a 256 "$FW" | cut -d' ' -f1)"
echo "F16: building guest probes"
mkdir -p "$SYSROOT_DIR/usr/local/bin"
"$CC" -arch "$TARGET_ARCH" -O0 -Wall -Wno-incompatible-sysroot -o "$SYSROOT_DIR/usr/local/bin/f16-prefs-probe" "$ROOT/tools/tests/F16-prefs-probe.c" \
  --sysroot="$RAVYN_SDKROOT" -F"$RAVYN_SDKROOT/System/Library/Frameworks" \
  -framework CoreFoundation -mmacos-version-min="$MACOS_VERSION_MIN"
"$CC" -arch "$TARGET_ARCH" -O0 -Wall -Wno-incompatible-sysroot -o "$SYSROOT_DIR/usr/local/bin/f16-distnoted-probe" "$ROOT/tools/tests/F16-distnoted-probe.c" \
  --sysroot="$RAVYN_SDKROOT" -F"$RAVYN_SDKROOT/System/Library/Frameworks" \
  -framework CoreFoundation -mmacos-version-min="$MACOS_VERSION_MIN"
"$CC" -arch "$TARGET_ARCH" -O0 -Wall -Wno-incompatible-sysroot -o "$SYSROOT_DIR/usr/local/bin/f16-bootstrap-probe" "$ROOT/tools/tests/F16-bootstrap-probe.c" \
  --sysroot="$RAVYN_SDKROOT" -F"$RAVYN_SDKROOT/System/Library/Frameworks" \
  -mmacos-version-min="$MACOS_VERSION_MIN"
"$CC" -arch "$TARGET_ARCH" -O0 -Wall -Wno-incompatible-sysroot -o "$SYSROOT_DIR/usr/local/bin/f16-xpc-probe" "$ROOT/tools/tests/F16-xpc-probe.c" \
  --sysroot="$RAVYN_SDKROOT" -F"$RAVYN_SDKROOT/System/Library/Frameworks" \
  -framework CoreFoundation -mmacos-version-min="$MACOS_VERSION_MIN"
"$CC" -arch "$TARGET_ARCH" -O0 -Wall -Wno-incompatible-sysroot -o "$SYSROOT_DIR/usr/local/bin/f16-loopq-probe" "$ROOT/tools/tests/F16-loopq-probe.c" \
  --sysroot="$RAVYN_SDKROOT" -F"$RAVYN_SDKROOT/System/Library/Frameworks" \
  -framework CoreFoundation -mmacos-version-min="$MACOS_VERSION_MIN"
chmod +x "$SYSROOT_DIR/usr/local/bin/f16-prefs-probe" "$SYSROOT_DIR/usr/local/bin/f16-distnoted-probe" "$SYSROOT_DIR/usr/local/bin/f16-bootstrap-probe" "$SYSROOT_DIR/usr/local/bin/f16-xpc-probe" "$SYSROOT_DIR/usr/local/bin/f16-loopq-probe"
echo "F16: staged artifacts"
shasum -a 256 \
  "$SYSROOT_DIR/usr/sbin/cfprefsd" \
  "$SYSROOT_DIR/usr/sbin/distnoted" \
  "$SYSROOT_DIR/System/Library/Frameworks/CoreFoundation.framework/Versions/A/CoreFoundation" \
  "$SYSROOT_DIR/usr/local/bin/f16-prefs-probe" \
  "$SYSROOT_DIR/usr/local/bin/f16-distnoted-probe" \
  "$SYSROOT_DIR/usr/local/bin/f16-bootstrap-probe" \
  "$SYSROOT_DIR/usr/local/bin/f16-xpc-probe" \
  "$SYSROOT_DIR/System/Library/LaunchDaemons/com.apple.cfprefsd.xpc.daemon.plist" \
  "$SYSROOT_DIR/System/Library/LaunchAgents/com.apple.cfprefsd.xpc.agent.plist" \
  "$SYSROOT_DIR/System/Library/LaunchDaemons/com.apple.distnoted.xpc.daemon.plist" \
  "$SYSROOT_DIR/System/Library/LaunchAgents/com.apple.distnoted.xpc.agent.plist"
echo "F16-BUILD: DONE"
