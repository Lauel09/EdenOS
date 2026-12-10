#!/bin/bash
# B1: rebuild ONLY Libraries/objc4 in the private build dir (never full world
# in a worktree).  Mirrors the per-component helpers: export top-level bmake
# vars, then build the component.  objc4's Makefile overrides `all` and does
# not build its .mm objects when invoked standalone from a worktree, so the
# objects are seeded from the main build and the sources touched by a header
# change are recompiled explicitly before the archive/dylib relink.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
# Main tree (coord/ beside it): `bmake world` already built this from the
# real Makefiles; the surgical worktree rebuild below would only fight it.
if [ -d "$ROOT/../coord" ]; then
    echo "B1-build-objc: main tree, using the bmake world build"; exit 0
fi
cd "$ROOT"

VARS="ROOT_SOURCE_DIR ROOT_BINARY_DIR TARGET_ARCH ARCH_CONFIGS KERNEL_CONFIGS \
PROD_VERSION PROD_FAMILY DEVEL DARWIN_VERSION LLVM_VERSION_MAJOR \
LLVM_VERSION_MINOR LLVM_VERSION_PATCH LLVM_VERSION PROD_MAJOR PROD_MINOR \
PROD_PATCH DARWIN_MAJOR DARWIN_MINOR DARWIN_PATCH MACOS_VERSION_MIN \
RUNTIME_SPEC_PATH OPSYS MACHINE BuildArch CpuArch \
XNU_SOURCE_DIR KEXT_SOURCE_DIR SDK_SOURCE_DIR PLATFORM_SOURCE_DIR \
RAVYN_SDKROOT RAVYN_SDKROOT_MACOSX SYSROOT_DIR TARGET_TRIPLE \
MAKEOBJDIRPREFIX TOOLCHAIN TOOLS SRCTOP OBJTOP SRCROOT OBJROOT \
MK_AUTO_OBJ MK_UNIFIED_OBJDIR HOST_CC HOST_CXX HOST_LD"
export SUBDIR=""
for v in $VARS; do
    val=$(env -u SUBDIR bmake -V "$v" 2>/dev/null || true)
    [ -n "$val" ] && export "$v=$val"
done
export CC="$TOOLS/clang"
export CXX="$TOOLS/clang++"
export LD="$TOOLS/ld64"
export HOST_LD="$TOOLS/ld64"
# objc4's Makefile already passes -mmacos-version-min; a copied
# MACOSX_DEPLOYMENT_TARGET makes clang reject a duplicate deployment target.
unset MACOSX_DEPLOYMENT_TARGET
# The .s assembly rules do not inherit --sysroot from COMMONFLAGS.
export AFLAGS="--sysroot=$RAVYN_SDKROOT"

# The SDK's objc headers are installed from this source by
# Developer/ravynOS.sdk/Makefile; refresh them the same way so libobjc (which
# includes <objc/NSObject.h> via objc-private.h) sees our source change.
cp -f "$ROOT/Libraries/objc4/runtime/NSObject.h" \
      "$RAVYN_SDKROOT/usr/include/objc/NSObject.h"

# Seed the component objdir with the previously built objects if empty.
OBJDIR="$ROOT/../build/Users/ariya/Documents/ravyn-os-test/ravynos/Libraries/objc4"
MAINOBJ="$ROOT/../../build/Users/ariya/Documents/ravyn-os-test/ravynos/Libraries/objc4"
if [ ! -f "$OBJDIR/runtime/NSObject.o" ] && [ -f "$MAINOBJ/runtime/NSObject.o" ]; then
    mkdir -p "$OBJDIR/runtime"
    cp -f "$MAINOBJ"/runtime/*.o "$OBJDIR/runtime/"
fi

# Recompile NSObject.o with the current header.  zsh does not word-split
# $COMMONFLAGS, so run the command through a /bin/sh script.
COMMONFLAGS="--target=${CpuArch}-apple-darwin --sysroot=$RAVYN_SDKROOT \
-mmacos-version-min=$MACOS_VERSION_MIN -momit-leaf-frame-pointer \
-fdollars-in-identifiers -fobjc-legacy-dispatch \
-fno-objc-convert-messages-to-runtime-calls -fblocks -Wno-deprecated-declarations \
-I$ROOT/Libraries/objc4/runtime -I$ROOT/Kernel/xnu/bsd \
-I$OBJDIR/../Libsystem/libsystem_kernel/mig_hdr/include \
-I$ROOT/Libraries/objc4/../Libsystem/private \
-I$ROOT/Libraries/objc4/../Libsystem/libsystem_blocks \
-I$RAVYN_SDKROOT/usr/local/include -I$RAVYN_SDKROOT/usr/local/include/kernel \
-I$RAVYN_SDKROOT/System/Library/Frameworks/System.framework/Versions/B/PrivateHeaders \
-I$ROOT_BINARY_DIR/$CpuArch -D_LIBC_NO_FEATURE_VERIFICATION -DTARGET_OS_IOSMAC=0 \
-DTARGET_OS_OSX=1 -D__OBJC2__ -DSUPPORT_PREOPT -DNDEBUG \
-DSUPPORT_DIRECT_THREAD_KEYS -DSUPPORT_RETURN_AUTORELEASE \
-DSUPPORT_NONPOINTER_ISA"
cat > /private/var/folders/70/3sf2jl0x4rz019_1qqpgmfz00000gn/T/opencode/b1-objc-cc.sh <<EOF
set -eu
exec "$TOOLS/clang" -ObjC++ $COMMONFLAGS -std=gnu++14 '-D_LIBCPP_VISIBLE=""' \
  -c "$ROOT/Libraries/objc4/runtime/NSObject.mm" -o "$OBJDIR/runtime/NSObject.o"
EOF
sh /private/var/folders/70/3sf2jl0x4rz019_1qqpgmfz00000gn/T/opencode/b1-objc-cc.sh 2>"$ROOT/out/B1-nsobject-compile.log"
# bmake's link rule resolves the bare object names in the objdir root.
cp -f "$OBJDIR/runtime/NSObject.o" "$OBJDIR/NSObject.o"

cd "$ROOT/Libraries/objc4"
env -u SUBDIR bmake -j2 libobjc.A.a
exec env -u SUBDIR bmake -j2 all
