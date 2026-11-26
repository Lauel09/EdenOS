#!/bin/bash
# D7: compile only the new object files, replace them in the seeded private
# archives, and relink the three changed Libsystem dylibs into the private
# sysroot.  Worktree source paths differ from the seeded objdir key, so a full
# `bmake all` of libsystem_c rebuilds unrelated .po targets that fail on
# missing SDK headers; replacing just our objects keeps the seeded build valid
# (same technique as D0's relink helper).
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
cd "$ROOT"

VARS="ROOT_SOURCE_DIR ROOT_BINARY_DIR TARGET_ARCH ARCH_CONFIGS KERNEL_CONFIGS \
PROD_VERSION PROD_FAMILY DEVEL DARWIN_VERSION LLVM_VERSION_MAJOR \
LLVM_VERSION_MINOR LLVM_VERSION_PATCH LLVM_VERSION PROD_MAJOR PROD_MINOR \
PROD_PATCH DARWIN_MAJOR DARWIN_MINOR DARWIN_PATCH MACOS_VERSION_MIN \
MACOSX_DEPLOYMENT_TARGET RUNTIME_SPEC_PATH OPSYS MACHINE BuildArch CpuArch \
XNU_SOURCE_DIR KEXT_SOURCE_DIR SDK_SOURCE_DIR PLATFORM_SOURCE_DIR \
RAVYN_SDKROOT RAVYN_SDKROOT_MACOSX SYSROOT_DIR TARGET_TRIPLE \
MAKEOBJDIRPREFIX TOOLCHAIN TOOLS SRCTOP OBJTOP SRCROOT OBJROOT \
MK_AUTO_OBJ MK_UNIFIED_OBJDIR HOST_CC HOST_CXX HOST_LD"
export SUBDIR=""
for v in $VARS; do
    val=$(env -u SUBDIR bmake -V "$v" 2>/dev/null || true)
    [ -n "$val" ] && export "$v=$val"
done
export CC="$TOOLS/clang" CXX="$TOOLS/clang++" LD="$TOOLS/ld64" HOST_LD="$TOOLS/ld64"
export SHLIB_FULLVERSION=
unset MACOSX_DEPLOYMENT_TARGET

# Restore the seeded libSystem TBD stubs deleted by the first full link.
SDK_LIB="$RAVYN_SDKROOT/usr/lib"
BTD=$(CDPATH= cd -- "$ROOT/../build/tbd-backup" && pwd)
for t in libSystem.tbd libSystem.B.tbd libobjc.tbd; do
    [ -f "$SDK_LIB/$t" ] || cp -f "$BTD/$t" "$SDK_LIB/$t"
done

C="$ROOT/Libraries/Libsystem/libsystem_c"
D="$ROOT/Libraries/Libsystem/libsystem_darwin"
X="$ROOT/Libraries/Libsystem/libxpc"
OBJ_C=$(cd "$C" && env -u SUBDIR bmake -V .OBJDIR 2>/dev/null)
OBJ_D=$(cd "$D" && env -u SUBDIR bmake -V .OBJDIR 2>/dev/null)
OBJ_X=$(cd "$X" && env -u SUBDIR bmake -V .OBJDIR 2>/dev/null)

# --- libsystem_c: sbrk/sigaltstack -> libBase.a -> libsystem_c.dylib ---
# libBase inherits only its own CFLAGS when built directly; pass the top-level
# libsystem_c CFLAGS (which add -isystem $ROOT_BINARY_DIR/$CpuArch for the
# generated libc-features.h), with ${.CURDIR} expanded, as D0's helper does.
LCFLAGS=$(cd "$C" && env -u SUBDIR bmake -V CFLAGS 2>/dev/null)
LDEFS=$(cd "$C" && env -u SUBDIR bmake -V COMMON_DEFS 2>/dev/null)
LCFLAGS=${LCFLAGS//\$\{.CURDIR\}/$C}
(cd "$C/libBase" && env -u SUBDIR bmake CFLAGS="$LCFLAGS" COMMON_DEFS="$LDEFS" \
    d7_exports.o d7_math.o d7_libc2.o d7_libc3.o)
ar -r "$OBJ_C/libBase/libBase.a" "$OBJ_C/libBase/d7_exports.o" \
    "$OBJ_C/libBase/d7_math.o" "$OBJ_C/libBase/d7_libc2.o" \
    "$OBJ_C/libBase/d7_libc3.o"
CFLAGS_LINK="-mmacos-version-min=$MACOS_VERSION_MIN -Wl,-syslibroot,$RAVYN_SDKROOT/usr/lib \
 -Wl,-current_version,1353.0.10 -Wl,-compatibility_version,1.0.0 \
 -Wl,-install_name,/usr/lib/system/libsystem_c.dylib -umbrella System \
 -L$RAVYN_SDKROOT/usr/lib/system -L$RAVYN_SDKROOT/usr/lib -Wl,-search_paths_first -Wl,-all_load \
 $OBJ_C/libPlatform/libPlatform.a $OBJ_C/libBase/libBase.a \
 $OBJ_C/libNetBSD/libNetBSD.a $OBJ_C/libFortifySource/libFortifySource.a \
 $OBJ_C/libFreeBSD/libFreeBSD.a $OBJ_C/libTRE/libTRE.a \
 $OBJ_C/vCancelable/libvCancelable.a $OBJ_C/vDarwinExtsn/libvDarwinExtsn.a \
 $OBJ_C/vInode32/libvInode32.a $OBJ_C/vPre1050/libvPre1050.a \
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

# --- libsystem_darwin: os_variant_is_basesystem / os_boot_mode_query ---
(cd "$D" && env -u SUBDIR bmake d7_variant.o)
ar -r "$OBJ_D/libsystem_darwin.a" "$OBJ_D/d7_variant.o"
"$CC" -fuse-ld="$LD" -shared -dylib -o "$OBJ_D/libsystem_darwin.dylib" \
 -Wl,-force_load,"$OBJ_D/libsystem_darwin.a" \
 --target="$CpuArch"-apple-darwin -Wl,-syslibroot,"$RAVYN_SDKROOT" \
 -mmacos-version-min="$MACOS_VERSION_MIN" -nostdlib -nodefaultlibs \
 -Wl,-current_version,10.15.0 -Wl,-compatibility_version,1.0.0 \
 -Wl,-search_paths_first -umbrella System \
 -Wl,-install_name,/usr/lib/system/libsystem_darwin.dylib \
 -L"$RAVYN_SDKROOT"/usr/lib/system -lsystem_kernel \
 -L"$OBJ_D"/../../dyld -ldyld -lsystem_malloc -lsystem_platform \
 -lsystem_pthread -lsystem_c -lunwind -ldyld -lsystem_m -lsystem_trace \
 -llaunch -ldispatch -lxpc

# --- libxpc: coalition keys / string-no-copy / entitlement SPIs ---
(cd "$X" && env -u SUBDIR bmake d7_exports.o)
# xpc_type.o carries _xpc_type_pointer / xpc_typemap for the new pointer type.
(cd "$X" && env -u SUBDIR bmake xpc_type.o)
ar -r "$OBJ_X/libxpc.a" "$OBJ_X/d7_exports.o" "$OBJ_X/xpc_type.o"
"$CC" -fuse-ld="$LD" -shared -dylib -o "$OBJ_X/libxpc.dylib" \
 -Wl,-force_load,"$OBJ_X/libxpc.a" \
 -Wl,-syslibroot,"$RAVYN_SDKROOT"/usr/lib \
 -mmacos-version-min="$MACOS_VERSION_MIN" -umbrella System \
 -L"$OBJ_X"/../../MiscLibs -lsbuf -lnv \
 -L"$RAVYN_SDKROOT"/usr/lib -Wl,-upward-lobjc \
 -L"$RAVYN_SDKROOT"/usr/lib/system -ldispatch -lsystem_c \
 -lsystem_platform -lsystem_kernel -lsystem_blocks -lsystem_malloc \
 -llaunch -ldyld -lsystem_pthread \
 -Wl,-install_name,/usr/lib/system/libxpc.dylib \
 -Wl,-current_version,1738.0.17 -Wl,-compatibility_version,1.0.0

# --- libsystem_malloc / libsystem_pthread (batch 11) ---
MA="$ROOT/Libraries/Libsystem/libsystem_malloc"
OBJ_MA=$(cd "$MA" && env -u SUBDIR bmake -V .OBJDIR 2>/dev/null)
"$TOOLS/clang" --sysroot="$RAVYN_SDKROOT" -mmacos-version-min="$MACOS_VERSION_MIN" \
 -c "$MA/d7_malloc.c" -o "$OBJ_MA/d7_malloc.o"
ar -r "$OBJ_MA/libsystem_malloc.a" "$OBJ_MA/d7_malloc.o"
"$CC" --sysroot="$RAVYN_SDKROOT" -mmacos-version-min="$MACOS_VERSION_MIN" \
 -shared -dylib -umbrella System -o "$OBJ_MA/libsystem_malloc.dylib" \
 -Wl,-install_name,/usr/lib/system/libsystem_malloc.dylib \
 -Wl,-current_version,283 -Wl,-compatibility_version,1.0.0 \
 -Wl,-search_paths_first -L"$RAVYN_SDKROOT/usr/lib/system" \
 -Wl,-force_load,"$OBJ_MA/libsystem_malloc.a" \
 -lCrashReporterClient -lsystem_platform -Wl,-upward-lsystem_c \
 -ldyld -lsystem_kernel \
 -Wl,-interposable_list,"$MA/xcodeconfig/interposable.list"

PT="$ROOT/Libraries/Libsystem/libsystem_pthread"
OBJ_PT=$(cd "$PT" && env -u SUBDIR bmake -V .OBJDIR 2>/dev/null)
"$TOOLS/clang" --sysroot="$RAVYN_SDKROOT" -mmacos-version-min="$MACOS_VERSION_MIN" \
 -c "$PT/d7_pthread.c" -o "$OBJ_PT/d7_pthread.o"
ar -r "$OBJ_PT/libsystem_pthread.a" "$OBJ_PT/d7_pthread.o"
"$CC" --sysroot="$RAVYN_SDKROOT" -mmacos-version-min="$MACOS_VERSION_MIN" \
 -o "$OBJ_PT/libsystem_pthread.dylib" \
 -Wl,-install_name,/usr/lib/system/libsystem_pthread.dylib \
 -Wl,-current_version,416.0.6 -Wl,-compatibility_version,1.0.0 \
 -shared -dylib -rdynamic -nodefaultlibs -Wl,-search_paths_first -all_load \
 -L"$RAVYN_SDKROOT/usr/lib/system" -umbrella System \
 -Wl,-force_load,"$OBJ_PT/libsystem_pthread.a" \
 -ldyld -lsystem_platform -lsystem_c -lsystem_kernel -lcompiler_rt \
 -Wl,-dirty_data_list,"$PT/xcodescripts/pthread.dirty" \
 -Wl,-alias_list,"$PT/xcodescripts/pthread.aliases"

# --- libcache: public cache.h API + three exported callbacks ---
CA="$ROOT/Libraries/Libsystem/libcache"
OBJ_CA=$(cd "$CA" && env -u SUBDIR bmake -V .OBJDIR 2>/dev/null)
mkdir -p "$RAVYN_SDKROOT/usr/include" "$SYSROOT_DIR/usr/include"
cp -f "$CA/cache.h" "$RAVYN_SDKROOT/usr/include/"
cp -f "$CA/cache.h" "$SYSROOT_DIR/usr/include/"
"$TOOLS/clang" --sysroot="$RAVYN_SDKROOT" -mmacos-version-min="$MACOS_VERSION_MIN" \
 -I"$CA" -c "$CA/cache.c" -o "$OBJ_CA/cache.o"
ar -r "$OBJ_CA/libcache.a" "$OBJ_CA/cache.o"
"$CC" -fuse-ld="$LD" -shared -dylib -o "$OBJ_CA/libcache.dylib" \
 -Wl,-force_load,"$OBJ_CA/libcache.a" \
 --sysroot="$RAVYN_SDKROOT" -mmacos-version-min="$MACOS_VERSION_MIN" \
 -Wl,-current_version,187 -Wl,-compatibility_version,1 \
 -umbrella System -Wl,-install_name,/usr/lib/system/libcache.dylib

# --- libsystem_sandbox: rootless SPIs ---
S="$ROOT/Libraries/Libsystem/libsystem_sandbox"
OBJ_S=$(cd "$S" && env -u SUBDIR bmake -V .OBJDIR 2>/dev/null)
(cd "$S" && env -u SUBDIR bmake d7_rootless.o d7_sandbox_data.o)
ar -r "$OBJ_S/libsystem_sandbox.a" "$OBJ_S/d7_rootless.o" \
    "$OBJ_S/d7_sandbox_data.o"
"$CC" -fuse-ld="$LD" -shared -dylib -o "$OBJ_S/libsystem_sandbox.dylib" \
 -Wl,-force_load,"$OBJ_S/libsystem_sandbox.a" \
 --sysroot="$RAVYN_SDKROOT" -mmacos-version-min="$MACOS_VERSION_MIN" \
 -Wl,-current_version,1217.0.27 -Wl,-compatibility_version,1 \
 -umbrella System -Wl,-install_name,/usr/lib/system/libsystem_sandbox.dylib

# --- libmacho: slot_name SPI ---
M="$ROOT/Libraries/Libsystem/libmacho"
OBJ_M=$(cd "$M" && env -u SUBDIR bmake -V .OBJDIR 2>/dev/null)
"$TOOLS/clang" --sysroot="$RAVYN_SDKROOT" -mmacos-version-min="$MACOS_VERSION_MIN" \
 -I"$ROOT/Developer/Default.xctoolchain/include/mach-o" \
 -Wno-nullability-completeness -c "$M/d7_slot.c" -o "$OBJ_M/d7_slot.o"
ar -r "$OBJ_M/libmacho.a" "$OBJ_M/d7_slot.o"
"$CC" -fuse-ld="$LD" -shared -dylib -umbrella System \
 -o "$OBJ_M/libmacho.dylib" \
 -Wl,-install_name,/usr/lib/system/libmacho.dylib \
 -Wl,-current_version,949.0.1 -Wl,-compatibility_version,1.0.0 \
 -Wl,-force_load,"$OBJ_M/libmacho.a" \
 -L"$RAVYN_SDKROOT/usr/lib/system" -L"$RAVYN_SDKROOT/usr/lib" -lSystem

# --- libsystem_trace: os_trace / activity SPIs ---
T="$ROOT/Libraries/Libsystem/libsystem_trace"
OBJ_T=$(cd "$T" && env -u SUBDIR bmake -V .OBJDIR 2>/dev/null)
(cd "$T" && env -u SUBDIR bmake d7_trace.o)
ar -r "$OBJ_T/libsystem_trace.a" "$OBJ_T/d7_trace.o"
"$CC" -fuse-ld="$LD" -shared -dylib -o "$OBJ_T/libsystem_trace.dylib" \
 -Wl,-force_load,"$OBJ_T/libsystem_trace.a" \
 --sysroot="$RAVYN_SDKROOT" -mmacos-version-min="$MACOS_VERSION_MIN" \
 -Wl,-install_name,/usr/lib/system/libsystem_trace.dylib \
 -Wl,-current_version,1147.0.3 -Wl,-compatibility_version,1 \
 -L"$RAVYN_SDKROOT/usr/lib/system" -L"$RAVYN_SDKROOT/usr/lib" \
 -umbrella System -Wl,-upward-lobjc \
 -lsystem_c -lsystem_platform -ldispatch -ldyld

# --- libsystem_kernel: mach_task_is_self / spawnattr archpref ---
K="$ROOT/Libraries/Libsystem/libsystem_kernel"
OBJ_K=$(cd "$K" && env -u SUBDIR bmake -V .OBJDIR 2>/dev/null)
"$TOOLS/clang" --target="$CpuArch"-apple-darwin --sysroot="$RAVYN_SDKROOT" \
 -mmacos-version-min="$MACOS_VERSION_MIN" -D__DARWIN_UNIX03 \
 -I"$ROOT/Kernel/xnu/bsd" -I"$RAVYN_SDKROOT/usr/local/include" \
 -c "$K/d7_mach.c" -o "$OBJ_K/d7_mach.o"
ar -r "$OBJ_K/libsystem_kernel.a" "$OBJ_K/d7_mach.o"
"$TOOLS/llvm-libtool-darwin" -static -no_warning_for_no_symbols \
 -o "$OBJ_K/libkernel.a" "$OBJ_K/libsystem_kernel.a" \
 "$OBJ_K/libmach.a" "$OBJ_K/libsyscalls.a"
"$CC" -shared -dylib -fuse-ld="$LD" -nostdlib \
 -o "$OBJ_K/libsystem_kernel.dylib" -umbrella System \
 -mmacos-version-min="$MACOS_VERSION_MIN" \
 -L"$RAVYN_SDKROOT/usr/lib/system" \
 -Wl,-install_name,/usr/lib/system/libsystem_kernel.dylib \
 -Wl,-current_version,6153.0.168 -Wl,-compatibility_version,1.0.0 \
 -Wl,-force_load,"$OBJ_K/libkernel.a" \
 -Wl,-force_load,"$OBJ_K/_libc_funcptr.o" \
 -L"$RAVYN_SDKROOT/usr/lib/system" -lsystem_c -ldyld

for lib in libsystem_c libsystem_darwin libxpc libcache libmacho libsystem_malloc libsystem_pthread libsystem_sandbox libsystem_trace libsystem_kernel; do
    case "$lib" in
        libsystem_c) src=$OBJ_C/libsystem_c.dylib ;;
        libsystem_darwin) src=$OBJ_D/libsystem_darwin.dylib ;;
        libxpc) src=$OBJ_X/libxpc.dylib ;;
        libcache) src=$OBJ_CA/libcache.dylib ;;
        libmacho) src=$OBJ_M/libmacho.dylib ;;
        libsystem_malloc) src=$OBJ_MA/libsystem_malloc.dylib ;;
        libsystem_pthread) src=$OBJ_PT/libsystem_pthread.dylib ;;
        libsystem_sandbox) src=$OBJ_S/libsystem_sandbox.dylib ;;
        libsystem_trace) src=$OBJ_T/libsystem_trace.dylib ;;
        libsystem_kernel) src=$OBJ_K/libsystem_kernel.dylib ;;
    esac
    mkdir -p "$SYSROOT_DIR/usr/lib/system" "$RAVYN_SDKROOT/usr/lib/system"
    cp -f "$src" "$SYSROOT_DIR/usr/lib/system/"
    cp -f "$src" "$RAVYN_SDKROOT/usr/lib/system/"
    rm -f "$RAVYN_SDKROOT/usr/lib/system/$lib.tbd"
done
echo "D7-build: PASS"
