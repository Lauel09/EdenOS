#!/bin/bash
# W5 helper: rebuild ONLY Libraries/Libsystem in the private build dir,
# exporting the top-level bmake variables so the subdir make has the right
# sysroot/toolchain.  This avoids the full Developer/LLVM rebuild that
# `bmake Libraries` triggers in a fresh worktree (CMake caches absolute paths).
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
cd "$ROOT"
# Z8: this helper drives bmake on Libraries/Libsystem, so it inherits world's
# warning flags from that Makefile + bsd.sys.mk exactly; no override needed.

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
# The real build overrides CC to the ravynOS cross clang after the toolchain
# is built; top-level `bmake -V CC` still reports host `cc`.  Set it here.
export CC="$TOOLS/clang"
export CXX="$TOOLS/clang++"
export LD="$TOOLS/ld64"
export HOST_LD="$TOOLS/ld64"
# bsd.lib.mk also builds a versioned liblaunch.0.0.dylib; with the SHLIB_*
# version vars unset it emits "-compatibility_version .0" and a
# "-flat_namespace" link that modern ld64 rejects.  Each Makefile carries its
# own real -current_version/-compatibility_version in LDFLAGS, and the
# sysroot copy is the plain libX.dylib, so suppress bsd.lib.mk's extra
# versioned copy by exporting an empty SHLIB_FULLVERSION.
export SHLIB_FULLVERSION=
# Keep OBJROOT/MAKEOBJDIRPREFIX pointing at the private build's original-path
# objdir tree (symlinked in the private build, see handoff).
# The first full build deleted the seeded macOS libSystem TBD stubs after
# linking the real umbrella.  A relink needs them again to resolve atfork /
# keymgr references in init.o; the link rule deletes them at the end.
SDK_LIB="$RAVYN_SDKROOT/usr/lib"
BTD=$(CDPATH= cd -- "$ROOT/../build/tbd-backup" && pwd)
for t in libSystem.tbd libSystem.B.tbd; do
    [ -f "$SDK_LIB/$t" ] || cp -f "$BTD/$t" "$SDK_LIB/$t"
done
cd "$ROOT/Libraries/Libsystem/libsystem_c"
CFLAGS=$(env -u SUBDIR bmake -V CFLAGS 2>/dev/null || true)
COMMON_DEFS=$(env -u SUBDIR bmake -V COMMON_DEFS 2>/dev/null || true)
CFLAGS=${CFLAGS//\$\{.CURDIR\}/$ROOT/Libraries/Libsystem/libsystem_c}
cd "$ROOT/Libraries/Libsystem/libsystem_c/libFreeBSD"
exec env -u SUBDIR -u MACOSX_DEPLOYMENT_TARGET bmake -j2 CFLAGS="$CFLAGS -include$ROOT/Libraries/Libsystem/libsystem_c/fbsdcompat/_fbsd_compat_.h" COMMON_DEFS="$COMMON_DEFS" "$@"
