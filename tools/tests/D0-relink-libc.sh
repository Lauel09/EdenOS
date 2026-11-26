#!/bin/bash
# D0: update selected libsystem_c objects in the private build archives and
# relink libsystem_c.dylib.  Worktree source paths differ from the seeded
# objdir's key, which makes a full libsystem bmake rebuild of unrelated .po
# targets fail; replacing only the objects we changed keeps the build valid.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
cd "$ROOT"
# Reuse the W5 helper's environment export block.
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

C=$ROOT/Libraries/Libsystem/libsystem_c
cd "$C"
OBJDIR=$(env -u SUBDIR bmake -V .OBJDIR 2>/dev/null)
# Replace each named object (arg = relative object path under OBJDIR) in its
# archive (first path component, e.g. libFreeBSD/locale/FreeBSD/setlocale.o).
for obj in "$@"; do
    [ -f "$OBJDIR/$obj" ] || { echo "D0-relink: missing object $obj" >&2; exit 2; }
    ar_name=$(basename "$obj")
    archive=${obj%%/*}
    [ -f "$OBJDIR/$archive/$archive.a" ] || {
        echo "D0-relink: missing archive $archive.a" >&2; exit 2; }
    ar -r "$OBJDIR/$archive/$archive.a" "$OBJDIR/$obj"
    echo "D0-relink: replaced $ar_name in $archive.a"
done

S="$RAVYN_SDKROOT"
LDFLAGS="-mmacos-version-min=$MACOS_VERSION_MIN -Wl,-syslibroot,$S/usr/lib \
 -Wl,-current_version,1353.0.10 -Wl,-compatibility_version,1.0.0 \
 -Wl,-install_name,/usr/lib/system/libsystem_c.dylib -umbrella System \
 -L$S/usr/lib/system -L$S/usr/lib -Wl,-search_paths_first -Wl,-all_load \
 $OBJDIR/libPlatform/libPlatform.a $OBJDIR/libBase/libBase.a \
 $OBJDIR/libNetBSD/libNetBSD.a $OBJDIR/libFortifySource/libFortifySource.a \
 $OBJDIR/libFreeBSD/libFreeBSD.a $OBJDIR/libTRE/libTRE.a \
 $OBJDIR/vCancelable/libvCancelable.a $OBJDIR/vDarwinExtsn/libvDarwinExtsn.a \
 $OBJDIR/vInode32/libvInode32.a $OBJDIR/vPre1050/libvPre1050.a \
 -llaunch -Wl,-upward-lsystem_blocks -Wl,-upward-lxpc -Wl,-upward-ldispatch \
 -Wl,-upward-lsystem_asl -Wl,-upward-lsystem_info -Wl,-upward-lsystem_notify \
 -Wl,-upward-lsystem_trace -Wl,-upward-lmacho \
 -Wl,-interposable_list,$OBJDIR/interposable.list \
 -Wl,-unexported_symbols_list,$OBJDIR/unexport.list \
 -Wl,-alias_list,$C/xcodescripts/alias.list \
 -Wl,-order_file,$C/xcodescripts/Libc.order \
 -lsystem_malloc -lsystem_platform -lsystem_pthread -lsystem_kernel \
 -lmacho -ldyld -lsystem_m -lCrashReporterClient"
"$CC" -shared -dylib -fuse-ld="$LD" -o "$OBJDIR/libsystem_c.dylib" $LDFLAGS
mkdir -p "$SYSROOT_DIR/usr/lib/system" "$RAVYN_SDKROOT/usr/lib/system"
cp -f "$OBJDIR/libsystem_c.dylib" "$SYSROOT_DIR/usr/lib/system/"
cp -f "$OBJDIR/libsystem_c.dylib" "$RAVYN_SDKROOT/usr/lib/system/"
rm -f "$RAVYN_SDKROOT/usr/lib/system/libsystem_c.tbd"
echo "D0-relink: PASS libsystem_c.dylib -> $SYSROOT_DIR/usr/lib/system"
