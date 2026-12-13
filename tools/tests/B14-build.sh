#!/bin/sh
set -eu
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
EDEN_TOP=$ROOT/..
[ -d "$EDEN_TOP/build" ] && [ -d "$EDEN_TOP/coord" ] || EDEN_TOP=$ROOT/../..
BUILD=$(CDPATH= cd -- "$EDEN_TOP/build" && pwd -P)
COORD=$(CDPATH= cd -- "$EDEN_TOP/coord" && pwd -P)
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
OUT=$ROOT/out/B14/stable
OBJ=$ROOT/out/B14/obj-cc
WRAP=$ROOT/out/B14/tools
SYSROOT_DIR=${SYSROOT_DIR:-$BUILD/sysroot-B14}
MAKEOBJDIRPREFIX=${MAKEOBJDIRPREFIX:-$BUILD/out/arm64-obj-B14}
mkdir -p "$OUT" "$OBJ" "$WRAP" "$SYSROOT_DIR" "$MAKEOBJDIRPREFIX"
printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s" --target=aarch64-apple-darwin "$@"\n' "$TC/usr/bin/clang" > "$WRAP/clang-arm64"
printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s" --target=aarch64-apple-darwin "$@"\n' "$TC/usr/bin/clang++" > "$WRAP/clang++-arm64"
chmod +x "$WRAP/clang-arm64" "$WRAP/clang++-arm64"
want() {
	[ "$#" -eq 0 ] && return 0
	for a in "$@"; do
		[ "$a" = all ] && return 0
		[ "$a" = "$_t" ] && return 0
	done
	return 1
}
LOCK=$COORD/buildlock
_deadline=$(( $(date +%s) + 900 ))
until mkdir "$LOCK" 2>/dev/null; do
	[ "$(date +%s)" -lt "$_deadline" ] || { echo "B14-build: FAIL buildlock busy >900s" >&2; exit 1; }
	sleep 3
done
printf 'B14 %s B14-build\n' "$$" > "$LOCK/owner"
trap 'rm -rf "$LOCK"' EXIT INT TERM
CC=$WRAP/clang-arm64
_t=cc
if want "$@"; then
	SRC=$ROOT/Libraries/Libsystem/CommonCrypto
	CFLAGS="-O2 -w -fno-common --sysroot=$SDK -I$ROOT/Kernel/Extensions/corecrypto/include -mmacos-version-min=10.15"
	OBJS=""
	for f in X4CommonDigest Z7CommonCorecrypto C10CommonCrypto D3GCM D3CAST D3BLOWFISH D3SPI D3KDF D4BN D3RSA D4EC D4BNapi D4DH B14ccder B14shims; do
		$CC $CFLAGS -c -o "$OBJ/$f.o" "$SRC/$f.c"
		OBJS="$OBJS $OBJ/$f.o"
	done
	$CC -shared -dylib -umbrella System -fuse-ld=$TC/usr/bin/ld64 --sysroot=$SDK -mmacos-version-min=10.15 -o "$OUT/libcommonCrypto.dylib" $OBJS -Wl,-install_name,/usr/lib/system/libcommonCrypto.dylib -Wl,-current_version,60165 -Wl,-compatibility_version,1.0.0 -L$SDK/usr/lib/system -lSystem
	mkdir -p "$SYSROOT_DIR/usr/lib/system"
	cp -f "$OUT/libcommonCrypto.dylib" "$SYSROOT_DIR/usr/lib/system/libcommonCrypto.dylib"
	shasum -a 256 "$OUT/libcommonCrypto.dylib"
fi
_t=bsm
if want "$@"; then
	BSRC=$ROOT/Libraries/openbsm/libbsm
	BOBJ=$ROOT/out/B14/obj-bsm
	mkdir -p "$BOBJ"
	BCFLAGS="--sysroot=$SDK -mmacos-version-min=10.15 -DHAVE_CONFIG_H -DUSE_SYS_ENDIAN_H=1 -I$ROOT/Libraries/openbsm/config -I$ROOT/Libraries/openbsm -I$ROOT/Libraries/openbsm/sys -D__DARWIN_ONLY_64_BIT_INO_T=1 -w"
	for f in bsm_audit bsm_class bsm_control bsm_domain bsm_errno bsm_event bsm_fcntl bsm_flags bsm_io bsm_mask bsm_notify bsm_socket_type bsm_token bsm_user bsm_wrappers bsm_sflags; do
		$CC $BCFLAGS -c -o "$BOBJ/$f.o" "$BSRC/$f.c"
	done
	ar rcs "$BOBJ/libbsm.a" "$BOBJ"/bsm_*.o
	$CC -fuse-ld=$TC/usr/bin/ld64 -shared -dylib -o "$OUT/libbsm.0.dylib" -Wl,-force_load,"$BOBJ/libbsm.a" --sysroot=$SDK -mmacos-version-min=10.15 -Wl,-current_version,1 -Wl,-compatibility_version,1 -Wl,-install_name,/usr/lib/libbsm.0.dylib
	mkdir -p "$SYSROOT_DIR/usr/lib"
	cp -f "$OUT/libbsm.0.dylib" "$SYSROOT_DIR/usr/lib/libbsm.0.dylib"
	shasum -a 256 "$OUT/libbsm.0.dylib"
fi
export TARGET_ARCH=arm64 SYSROOT_DIR RAVYN_SDKROOT=$SDK MAKEOBJDIRPREFIX MAKESYSPATH=$ROOT/BSD/share/mk MACOS_VERSION_MIN=10.15
_b14_sysroot=$SYSROOT_DIR
_b14_obj=$MAKEOBJDIRPREFIX
for v in ROOT_SOURCE_DIR ROOT_BINARY_DIR TOOLS DEVEL; do eval "val=\$(env -u SUBDIR bmake -C "$ROOT" -V "$v" 2>/dev/null || true)"; [ -n "$val" ] && export "$v=$val"; done
SYSROOT_DIR=$_b14_sysroot
MAKEOBJDIRPREFIX=$_b14_obj
export SYSROOT_DIR MAKEOBJDIRPREFIX
TOOLS=$TC/usr/bin
_t=cf
if want "$@"; then
	CFOBJ=$MAKEOBJDIRPREFIX$ROOT/Frameworks/CoreFoundation
	SRC=$ROOT/Frameworks/CoreFoundation
	CRT=$RAVYN_SDKROOT/usr/lib/libclang_rt.osx.a
	VERSION=$(sed -n 's/^VERSION=//p' "$SRC/MakefileVersion")
	FW=$CFOBJ/CoreFoundation.framework/Versions/A/CoreFoundation
	mkdir -p "$(dirname "$FW")" "$SYSROOT_DIR/System/Library/Frameworks/CoreFoundation.framework/Versions/A"
	rm -f "$CFOBJ/CFBase.o" "$CFOBJ/A8NSConstants.o"
	export CC="$WRAP/clang-arm64" CXX="$WRAP/clang++-arm64"
	env -u SUBDIR bmake -m "$ROOT/BSD/share/mk" TARGET_ARCH=arm64 SYSROOT_DIR="$SYSROOT_DIR" RAVYN_SDKROOT="$RAVYN_SDKROOT" MAKEOBJDIRPREFIX="$MAKEOBJDIRPREFIX" -C "$SRC" CFBase.o A8NSConstants.o || { echo "B14-build: CFBase/A8 rc=$?" >&2; exit 1; }
	for o in CFBase A8NSConstants; do if [ -f "$SRC/$o.o" ]; then cp -f "$SRC/$o.o" "$CFOBJ/$o.o"; rm -f "$SRC/$o.o" "$SRC/$o.d"; fi; done
	"$TOOLS/clang" -arch arm64 -ObjC -DCF_BUILDING_CF -DDEPLOYMENT_TARGET_MACOSX -DVERSION="$VERSION" --sysroot="$RAVYN_SDKROOT" -I"$SRC" -mmacos-version-min=10.15 -c "$SRC/F15Shim.c" -o "$CFOBJ/F15Shim.o"
	"$TOOLS/clang" -arch arm64 -ObjC -fblocks -DCF_BUILDING_CF -DDEPLOYMENT_TARGET_MACOSX -DVERSION="$VERSION" --sysroot="$RAVYN_SDKROOT" -I"$SRC" -mmacos-version-min=10.15 -c "$SRC/CFXPCBridge.c" -o "$CFOBJ/CFXPCBridge.o"
	"$TOOLS/ar" r "$CFOBJ/libCoreFoundation.a" "$CFOBJ/CFBase.o" "$CFOBJ/A8NSConstants.o" "$CFOBJ/F15Shim.o" "$CFOBJ/CFXPCBridge.o"
	"$TOOLS/ranlib" "$CFOBJ/libCoreFoundation.a" 2>/dev/null || true
	"$WRAP/clang-arm64" -arch arm64 -shared -dylib -o "$FW" -Wl,-force_load,"$CFOBJ/libCoreFoundation.a" -fexceptions -Wl,-init,___CFInitialize -Wl,-compatibility_version,150 -Wl,-current_version,"$VERSION" -Wl,-alias_list,"$SRC/SymbolAliases" -Wl,-sectcreate,__UNICODE,__csbitmaps,"$SRC/CFCharacterSetBitmaps.bitmap" -Wl,-sectcreate,__UNICODE,__properties,"$SRC/CFUniCharPropertyDatabase.data" -Wl,-sectcreate,__UNICODE,__data,"$SRC/CFUnicodeData-L.mapping" -Wl,-segprot,__UNICODE,r,r --sysroot="$RAVYN_SDKROOT" -F"$RAVYN_SDKROOT/System/Library/Frameworks" -framework System -L"$RAVYN_SDKROOT/usr/lib" -licucore -Wl,-reexported_symbols_list,"$SRC/A8ObjCClassReexports" -framework Foundation -Xlinker -reexport-lobjc "$CRT" -mmacos-version-min=10.15 -Wl,-install_name,/System/Library/Frameworks/CoreFoundation.framework/Versions/A/CoreFoundation || { echo "B14-build: CF link rc=$?" >&2; exit 1; }
	for s in __CFXPCCreateCFObjectFromXPCObject __NSIsNSString _CFAllocatorAllocateTyped; do "$TOOLS/nm" -gU "$FW" | grep -qF "$s" || { echo "B14-build: CF missing $s" >&2; exit 1; }; done
	cp -f "$FW" "$SYSROOT_DIR/System/Library/Frameworks/CoreFoundation.framework/Versions/A/CoreFoundation"
	cp -f "$FW" "$OUT/CoreFoundation"
	shasum -a 256 "$OUT/CoreFoundation"
fi
_t=launchd
if want "$@"; then
	( export ROOT_SOURCE_DIR=$ROOT ROOT_BINARY_DIR=$BUILD SYSROOT_DIR RAVYN_SDKROOT=$SDK MACOS_VERSION_MIN=10.15 TARGET_ARCH=arm64 TOOLCHAIN=$TC TOOLS=$TC/usr/bin MAKEOBJDIRPREFIX DEVEL=$ROOT/Developer CpuArch=arm64 CC=$WRAP/clang-arm64 CXX=$WRAP/clang++-arm64 LD=$TC/usr/bin/ld64; bmake -m "$ROOT/BSD/share/mk" -C "$ROOT/BSD/sbin/launchd" all ) || { echo "B14-build: launchd rc=$?" >&2; exit 1; }
	LDBIN=$SYSROOT_DIR/sbin/launchd
	[ -f "$LDBIN" ] || { echo "B14-build: missing $LDBIN" >&2; exit 1; }
	cp -f "$LDBIN" "$OUT/launchd"
	nm -gU "$OUT/launchd" 2>/dev/null | grep eden_launchd_pipe_demux || nm "$OUT/launchd" | grep eden_launchd_pipe_demux
	shasum -a 256 "$OUT/launchd"
fi
_t=xpc
if want "$@"; then
	( export ROOT_SOURCE_DIR=$ROOT ROOT_BINARY_DIR=$BUILD SYSROOT_DIR RAVYN_SDKROOT=$SDK MACOS_VERSION_MIN=10.15 TARGET_ARCH=arm64 TOOLCHAIN=$TC TOOLS=$TC/usr/bin MAKEOBJDIRPREFIX DEVEL=$ROOT/Developer CpuArch=arm64 CC=$WRAP/clang-arm64 CXX=$WRAP/clang++-arm64 LD=$TC/usr/bin/ld64; bmake -m "$ROOT/BSD/share/mk" -j2 -C "$ROOT/Libraries/MiscLibs" all ) || { echo "B14-build: misc rc=$?" >&2; exit 1; }
	( export ROOT_SOURCE_DIR=$ROOT ROOT_BINARY_DIR=$BUILD SYSROOT_DIR RAVYN_SDKROOT=$SDK MACOS_VERSION_MIN=10.15 TARGET_ARCH=arm64 TOOLCHAIN=$TC TOOLS=$TC/usr/bin MAKEOBJDIRPREFIX DEVEL=$ROOT/Developer CpuArch=arm64 CC=$WRAP/clang-arm64 CXX=$WRAP/clang++-arm64 LD=$TC/usr/bin/ld64; bmake -m "$ROOT/BSD/share/mk" -j2 -C "$ROOT/Libraries/Libsystem/libxpc" all ) || { echo "B14-build: xpc rc=$?" >&2; exit 1; }
	XPCDY=$SYSROOT_DIR/usr/lib/system/libxpc.dylib
	[ -f "$XPCDY" ] || { echo "B14-build: missing $XPCDY" >&2; exit 1; }
	cp -f "$XPCDY" "$OUT/libxpc.dylib"
	nm -gU "$OUT/libxpc.dylib" | grep -E 'xpc_pipe_create_from_port|xpc_pipe_interface_routine' | head -4
	shasum -a 256 "$OUT/libxpc.dylib"
fi
_t=objc
if want "$@"; then
	( export ROOT_SOURCE_DIR=$ROOT ROOT_BINARY_DIR=$BUILD SYSROOT_DIR RAVYN_SDKROOT=$SDK MACOS_VERSION_MIN=10.15 TARGET_ARCH=arm64 TOOLCHAIN=$TC TOOLS=$TC/usr/bin MAKEOBJDIRPREFIX DEVEL=$ROOT/Developer CpuArch=arm64 CC=$WRAP/clang-arm64 CXX=$WRAP/clang++-arm64 LD=$TC/usr/bin/ld64; bmake -m "$ROOT/BSD/share/mk" -j2 -C "$ROOT/Libraries/objc4" all ) || { echo "B14-build: objc rc=$?" >&2; exit 1; }
	OBJLIB=$SYSROOT_DIR/usr/lib/libobjc.A.dylib
	[ -f "$OBJLIB" ] || { echo "B14-build: missing $OBJLIB" >&2; exit 1; }
	cp -f "$OBJLIB" "$OUT/libobjc.A.dylib"
	otool -L "$OUT/libobjc.A.dylib" | head -2
	shasum -a 256 "$OUT/libobjc.A.dylib"
fi
_t=lcshim
if want "$@"; then
	$CC -O2 -w -fblocks --sysroot=$SDK -mmacos-version-min=10.15 -dynamiclib -o "$OUT/B14-lcshim.dylib" "$ROOT/tools/tests/B14-lcshim.c" -L$SDK/usr/lib/system -lxpc -lSystem -Wl,-undefined,dynamic_lookup
	shasum -a 256 "$OUT/B14-lcshim.dylib"
fi
_t=sniffd
if want "$@"; then
	$CC -O2 -w -fblocks --sysroot=$SDK -mmacos-version-min=10.15 -o "$OUT/B14-sniffd" "$ROOT/tools/tests/B14-sniffd.c" -L$SDK/usr/lib/system -lxpc -lSystem
	shasum -a 256 "$OUT/B14-sniffd"
fi
_t=xpctrip
if want "$@"; then
	$CC -O2 -w -fblocks --sysroot=$SDK -mmacos-version-min=10.15 -I"$ROOT/Libraries/Libsystem/libxpc" -o "$OUT/B14-xpctrip" "$ROOT/tools/tests/B14-xpctrip.c" -L$SDK/usr/lib/system -lxpc -lSystem
	shasum -a 256 "$OUT/B14-xpctrip"
fi
echo "B14-build: OK SYSROOT=$SYSROOT_DIR OBJ=$MAKEOBJDIRPREFIX"
