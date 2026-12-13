#!/bin/bash
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
if [ -d "$ROOT/../build" ]; then
    BASE=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
else
    BASE=$(CDPATH= cd -- "$ROOT/../../build" && pwd -P)
fi
COORD=$(CDPATH= cd -- "$BASE/../coord" && pwd -P)
cd "$ROOT"
export TARGET_ARCH=arm64
export MAKEOBJDIRPREFIX="$BASE/out/arm64-obj-C29"
export SYSROOT_DIR="$BASE/sysroot-C29"
export RAVYN_SDKROOT="$BASE/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
export MAKESYSPATH="$ROOT/BSD/share/mk"
mkdir -p "$MAKEOBJDIRPREFIX/tools"
TC="$BASE/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain"
printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s/usr/bin/clang" --target=aarch64-apple-darwin "$@"\n' "$TC" > "$MAKEOBJDIRPREFIX/tools/clang-arm64"
printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s/usr/bin/clang++" --target=aarch64-apple-darwin "$@"\n' "$TC" > "$MAKEOBJDIRPREFIX/tools/clang++-arm64"
chmod +x "$MAKEOBJDIRPREFIX/tools/clang-arm64" "$MAKEOBJDIRPREFIX/tools/clang++-arm64"
export CC="$MAKEOBJDIRPREFIX/tools/clang-arm64"
export CXX="$MAKEOBJDIRPREFIX/tools/clang++-arm64"
VARS="ROOT_SOURCE_DIR ROOT_BINARY_DIR TARGET_ARCH ARCH_CONFIGS KERNEL_CONFIGS \
PROD_VERSION PROD_FAMILY DEVEL DARWIN_VERSION LLVM_VERSION_MAJOR \
LLVM_VERSION_MINOR LLVM_VERSION_PATCH LLVM_VERSION PROD_MAJOR PROD_MINOR \
PROD_PATCH DARWIN_MAJOR DARWIN_MINOR DARWIN_PATCH MACOS_VERSION_MIN \
MACOSX_DEPLOYMENT_TARGET RUNTIME_SPEC_PATH OPSYS MACHINE BuildArch CpuArch \
XNU_SOURCE_DIR KEXT_SOURCE_DIR SDK_SOURCE_DIR PLATFORM_SOURCE_DIR \
RAVYN_SDKROOT RAVYN_SDKROOT_MACOSX SYSROOT_DIR TARGET_TRIPLE \
MAKEOBJDIRPREFIX TOOLCHAIN TOOLS SRCTOP OBJTOP SRCROOT OBJROOT \
MK_AUTO_OBJ MK_UNIFIED_OBJDIR HOST_CC HOST_CXX HOST_LD"
BM_ARGS="TARGET_ARCH=arm64 ROOT_SOURCE_DIR=$ROOT SRCTOP=$ROOT SRCROOT=$ROOT ROOT_BINARY_DIR=$BASE OBJTOP=$BASE SYSROOT_DIR=$SYSROOT_DIR MAKEOBJDIRPREFIX=$MAKEOBJDIRPREFIX RAVYN_SDKROOT=$RAVYN_SDKROOT"
export SUBDIR=""
for v in $VARS; do
    val=$(env -u SUBDIR bmake $BM_ARGS -V "$v" 2>/dev/null || true)
    [ -n "$val" ] && export "$v=$val"
done
export LD="$TOOLS/ld64" HOST_LD="$TOOLS/ld64"
export ROOT_SOURCE_DIR="$ROOT" SRCTOP="$ROOT" SRCROOT="$ROOT"
export ROOT_BINARY_DIR="$BASE" OBJTOP="$BASE"
export RAVYN_SDKROOT="$BASE/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
export SYSROOT_DIR="$BASE/sysroot-C29"
export MAKEOBJDIRPREFIX="$BASE/out/arm64-obj-C29"
export SHLIB_FULLVERSION=
unset MACOSX_DEPLOYMENT_TARGET
LOCK="$COORD/buildlock"
deadline=$((SECONDS + 900))
until mkdir "$LOCK" 2>/dev/null; do
    if [ "$SECONDS" -ge "$deadline" ]; then
        echo "C29-build: FAIL buildlock busy >900s" >&2
        exit 1
    fi
    sleep 3
done
printf 'C29 %s C29-build\n' "$$" > "$LOCK/owner"
trap 'rm -rf "$LOCK"' EXIT INT TERM
SHADOW="$ROOT/out/C29/sdkstub"
mkdir -p "$SHADOW"
for f in "$RAVYN_SDKROOT"/usr/lib/system/*.dylib; do ln -sf "$f" "$SHADOW/"; done
SDK_LIB="$RAVYN_SDKROOT/usr/lib"
C="$ROOT/Libraries/Libsystem/libsystem_c"
OBJ_C=$(cd "$C" && env -u SUBDIR bmake $BM_ARGS -V .OBJDIR 2>/dev/null)
LCFLAGS=$(cd "$C" && env -u SUBDIR bmake $BM_ARGS -V CFLAGS 2>/dev/null)
LDEFS=$(cd "$C" && env -u SUBDIR bmake $BM_ARGS -V COMMON_DEFS 2>/dev/null)
LCFLAGS=${LCFLAGS//\$\{.CURDIR\}/$C}
(cd "$C/libBase" && env -u SUBDIR bmake $BM_ARGS CFLAGS="$LCFLAGS" COMMON_DEFS="$LDEFS" c29_libc.o)
ar -r "$OBJ_C/libBase/libBase.a" "$OBJ_C/libBase/c29_libc.o"
(cd "$C/libFreeBSD" && env -u SUBDIR bmake $BM_ARGS CFLAGS="$LCFLAGS" COMMON_DEFS="$LDEFS" stdlib/FreeBSD/exit.o)
ar -r "$OBJ_C/libFreeBSD/libFreeBSD.a" "$OBJ_C/libFreeBSD/stdlib/FreeBSD/exit.o"
CFLAGS_LINK="-mmacos-version-min=$MACOS_VERSION_MIN -Wl,-syslibroot,$RAVYN_SDKROOT/usr/lib \
 -Wl,-current_version,1353.0.10 -Wl,-compatibility_version,1.0.0 \
 -Wl,-install_name,/usr/lib/system/libsystem_c.dylib -umbrella System \
 -L$ROOT/out/C29/sdkstub -L$RAVYN_SDKROOT/usr/lib/system -L$RAVYN_SDKROOT/usr/lib -Wl,-search_paths_first -Wl,-all_load \
 $OBJ_C/libPlatform/libPlatform.a $OBJ_C/libBase/libBase.a \
 $OBJ_C/libNetBSD/libNetBSD.a $OBJ_C/libFortifySource/libFortifySource.a \
 $OBJ_C/libFreeBSD/libFreeBSD.a $OBJ_C/libTRE/libTRE.a \
 $OBJ_C/vCancelable/libvCancelable.a \
 $OBJ_C/vDarwinExtsn/libvDarwinExtsn.a \
 -llaunch -Wl,-upward-lsystem_blocks -Wl,-upward-lxpc -Wl,-upward-ldispatch \
 -Wl,-upward-lsystem_asl -Wl,-upward-lsystem_info -Wl,-upward-lsystem_notify \
 -Wl,-upward-lsystem_trace -Wl,-upward-lmacho \
 -Wl,-interposable_list,$OBJ_C/interposable.list \
 -Wl,-unexported_symbols_list,$OBJ_C/unexport.list \
 -Wl,-alias_list,$C/xcodescripts/alias.list \
 -Wl,-order_file,$C/xcodescripts/Libc.order \
 -lsystem_malloc -lsystem_platform -lsystem_pthread -lsystem_kernel \
 -lmacho -ldyld -lsystem_m -lCrashReporterClient"
"$CC" -shared -dylib -fuse-ld="$LD" -o "$OBJ_C/libsystem_c.dylib" $CFLAGS_LINK
cp -f "$OBJ_C/libsystem_c.dylib" "$SHADOW/"
K="$ROOT/Libraries/Libsystem/libsystem_kernel"
OBJ_K=$(cd "$K" && env -u SUBDIR bmake $BM_ARGS -V .OBJDIR 2>/dev/null)
"$CC" --sysroot="$RAVYN_SDKROOT" -mmacos-version-min="$MACOS_VERSION_MIN" \
 -fdollars-in-identifiers -fno-common -fno-stack-protector \
 -D__DARWIN_ONLY_64_BIT_INO_T=1 -D__DARWIN_UNIX03 -DLIBSYSCALL_INTERFACE \
 -I"$ROOT/Kernel/xnu/bsd" -I"$RAVYN_SDKROOT/usr/local/include" \
 -I"$RAVYN_SDKROOT/usr/include" \
 -c "$K/c29_kernel.c" -o "$OBJ_K/c29_kernel.o"
ar -r "$OBJ_K/libsystem_kernel.a" "$OBJ_K/c29_kernel.o"
"$TOOLS/llvm-libtool-darwin" -static -no_warning_for_no_symbols \
 -o "$OBJ_K/libkernel.a" "$OBJ_K/libsystem_kernel.a" \
 "$OBJ_K/libmach.a" "$OBJ_K/libsyscalls.a"
"$CC" -shared -dylib -fuse-ld="$LD" -nostdlib \
 -o "$OBJ_K/libsystem_kernel.dylib" -umbrella System \
 -mmacos-version-min="$MACOS_VERSION_MIN" \
 -L"$ROOT/out/C29/sdkstub" -L"$RAVYN_SDKROOT/usr/lib/system" \
 -Wl,-install_name,/usr/lib/system/libsystem_kernel.dylib \
 -Wl,-current_version,6153.0.168 -Wl,-compatibility_version,1.0.0 \
 -Wl,-force_load,"$OBJ_K/libkernel.a" \
 -Wl,-force_load,"$OBJ_K/_libc_funcptr.o" \
 -L"$ROOT/out/C29/sdkstub" -L"$RAVYN_SDKROOT/usr/lib/system" -lsystem_c -ldyld
cp -f "$OBJ_K/libsystem_kernel.dylib" "$SHADOW/"
MA="$ROOT/Libraries/Libsystem/libsystem_malloc"
OBJ_MA=$(cd "$MA" && env -u SUBDIR bmake $BM_ARGS -V .OBJDIR 2>/dev/null)
(cd "$MA" && env -u SUBDIR bmake $BM_ARGS c29_malloc.o)
ar -r "$OBJ_MA/libsystem_malloc.a" "$OBJ_MA/c29_malloc.o"
"$CC" --sysroot="$RAVYN_SDKROOT" -mmacos-version-min="$MACOS_VERSION_MIN" \
 -shared -dylib -umbrella System -o "$OBJ_MA/libsystem_malloc.dylib" \
 -Wl,-install_name,/usr/lib/system/libsystem_malloc.dylib \
 -Wl,-current_version,283 -Wl,-compatibility_version,1.0.0 \
 -Wl,-search_paths_first -L"$ROOT/out/C29/sdkstub" -L"$RAVYN_SDKROOT/usr/lib/system" \
 -Wl,-force_load,"$OBJ_MA/libsystem_malloc.a" \
 -lCrashReporterClient -lsystem_platform -Wl,-upward-lsystem_c \
 -ldyld -lsystem_kernel \
 -Wl,-interposable_list,"$MA/xcodeconfig/interposable.list"
cp -f "$OBJ_MA/libsystem_malloc.dylib" "$SHADOW/"
PL="$ROOT/Libraries/Libsystem/libsystem_platform"
OBJ_PL=$(cd "$PL/dylib" && env -u SUBDIR bmake $BM_ARGS -V .OBJDIR 2>/dev/null)
(cd "$PL/dylib" && env -u SUBDIR bmake $BM_ARGS c29_platform.o lock.o)
ar -r "$OBJ_PL/libsystem_platform.a" "$OBJ_PL/c29_platform.o" "$OBJ_PL/lock.o"
"$CC" --sysroot="$RAVYN_SDKROOT" -shared -dylib \
 -Wl,-syslibroot,"$RAVYN_SDKROOT/usr/lib" -L"$ROOT/out/C29/sdkstub" \
 -mmacos-version-min="$MACOS_VERSION_MIN" -fuse-ld="$LD" \
 -Wl,-install_name,/usr/lib/system/libsystem_platform.dylib \
 -Wl,-current_version,220 -Wl,-compatibility_version,1.0.0 \
 -Wl,-search_paths_first -umbrella System \
 -Wl,-force_load,"$OBJ_PL/libsystem_platform.a" \
 -L"$ROOT/out/C29/sdkstub" -L"$RAVYN_SDKROOT/usr/lib/system" -L"$RAVYN_SDKROOT/usr/lib" \
 -lsystem_kernel -ldyld \
 -Wl,-alias_list,"$PL/xcodeconfig/libplatform.aliases" \
 -o "$OBJ_PL/libsystem_platform.dylib"
cp -f "$OBJ_PL/libsystem_platform.dylib" "$SHADOW/"
PT="$ROOT/Libraries/Libsystem/libsystem_pthread"
OBJ_PT=$(cd "$PT" && env -u SUBDIR bmake $BM_ARGS -V .OBJDIR 2>/dev/null)
(cd "$PT" && env -u SUBDIR bmake $BM_ARGS c29_pthread.o d7_pthread.o)
ar -r "$OBJ_PT/libsystem_pthread.a" "$OBJ_PT/c29_pthread.o" "$OBJ_PT/d7_pthread.o"
"$CC" --sysroot="$RAVYN_SDKROOT" -mmacos-version-min="$MACOS_VERSION_MIN" \
 -o "$OBJ_PT/libsystem_pthread.dylib" \
 -Wl,-install_name,/usr/lib/system/libsystem_pthread.dylib \
 -Wl,-current_version,416.0.6 -Wl,-compatibility_version,1.0.0 \
 -shared -dylib -rdynamic -nodefaultlibs -Wl,-search_paths_first -all_load \
 -L"$ROOT/out/C29/sdkstub" -L"$RAVYN_SDKROOT/usr/lib/system" -umbrella System \
 -Wl,-force_load,"$OBJ_PT/libsystem_pthread.a" \
 -ldyld -lsystem_platform -lsystem_c -lsystem_kernel -lcompiler_rt \
 -Wl,-dirty_data_list,"$PT/xcodescripts/pthread.dirty" \
 -Wl,-alias_list,"$PT/xcodescripts/pthread.aliases"
cp -f "$OBJ_PT/libsystem_pthread.dylib" "$SHADOW/"
IN="$ROOT/Libraries/Libsystem/libsystem_info"
OBJ_IN=$(cd "$IN" && env -u SUBDIR bmake $BM_ARGS -V .OBJDIR 2>/dev/null)
(cd "$IN" && env -u SUBDIR bmake $BM_ARGS c29_info.o)
ar -r "$OBJ_IN/libsystem_info.a" "$OBJ_IN/c29_info.o"
"$CC" -fuse-ld="$LD" -shared -dylib -o "$OBJ_IN/libsystem_info.dylib" \
 -Wl,-force_load,"$OBJ_IN/libsystem_info.a" \
 -Wl,-syslibroot,"$RAVYN_SDKROOT/usr/lib" -L"$ROOT/out/C29/sdkstub" -umbrella System \
 -L"$RAVYN_SDKROOT/usr/lib" -L"$ROOT/out/C29/sdkstub" -L"$RAVYN_SDKROOT/usr/lib/system" \
 -Wl,-current_version,"$PROD_VERSION" -Wl,-compatibility_version,1 \
 -Wl,-install_name,/usr/lib/system/libsystem_info.dylib \
 -lsystem_c -lxpc -lsystem_blocks -lsystem_malloc -lsystem_platform \
 -lsystem_kernel -lsystem_trace -lsystem_dnssd -lsystem_notify \
 -ldispatch -ldyld -lsystem_pthread \
 -mmacos-version-min="$MACOS_VERSION_MIN"
cp -f "$OBJ_IN/libsystem_info.dylib" "$SHADOW/"
mkdir -p "$SYSROOT_DIR/usr/lib/system"
for lib in libsystem_c libsystem_kernel libsystem_malloc libsystem_pthread libsystem_platform libsystem_info; do
    case "$lib" in
        libsystem_c) src=$OBJ_C/libsystem_c.dylib ;;
        libsystem_kernel) src=$OBJ_K/libsystem_kernel.dylib ;;
        libsystem_malloc) src=$OBJ_MA/libsystem_malloc.dylib ;;
        libsystem_pthread) src=$OBJ_PT/libsystem_pthread.dylib ;;
        libsystem_platform) src=$OBJ_PL/libsystem_platform.dylib ;;
        libsystem_info) src=$OBJ_IN/libsystem_info.dylib ;;
    esac
    file "$src"
    cp -f "$src" "$SYSROOT_DIR/usr/lib/system/"
done
echo "C29-build: PASS"
