#!/bin/bash
# C6-build-cf.sh -- rebuild CFBridging.o with the private NSMakeRange fix and
# relink libCoreFoundation via the existing A8 helper.  bmake writes objects
# next to the sources in this subdir context, so copy them into the real
# objdir (keyed by the original source path) before archiving.
set -eu
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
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
unset SUBDIR
export CC="$TOOLS/clang"
export CXX="$TOOLS/clang++"
export LD="$TOOLS/ld64"
export HOST_LD="$TOOLS/ld64"

CFOBJ="$ROOT/../build/Users/ariya/Documents/ravyn-os-test/ravynos/Frameworks/CoreFoundation"

echo "C6-CF: compiling CFBridging.o"
cd "$ROOT/Frameworks/CoreFoundation"
# bmake in a worktree source dir puts -I<source>/Frameworks/CoreFoundation on
# the command line; that directory holds a Linux-variant TargetConditionals.h
# (TARGET_OS_MAC=0), while the original objdir-based world build pointed -I at
# a path that does not exist and therefore picked up BSD/include's
# TARGET_OS_MAC=1.  Mirror the world layout and write objects straight into
# the objdir so no build product lands in the source tree.
CMD=$(env -u SUBDIR bmake -m "$ROOT/BSD/share/mk" -n CFBridging.o 2>/dev/null | \
      grep -m1 'clang.*CFBridging.c')
[ -n "$CMD" ] || { echo "C6-CF: FAIL: no compile command"; exit 1; }
CMD=$(printf '%s' "$CMD" | sed \
    -e "s|-I$ROOT/Frameworks/CoreFoundation|-I$CFOBJ|g" \
    -e "s|-MF\.depend\.CFBridging\.o|-MF$CFOBJ/.depend.C6-CFBridging.o|" \
    -e "s|-c CFBridging\.c -o CFBridging\.o|-c $ROOT/Frameworks/CoreFoundation/CFBridging.c -o $CFOBJ/CFBridging.o|")
eval "$CMD"

echo "C6-CF: updating libCoreFoundation.a"
"$TOOLS/ar" r "$CFOBJ/libCoreFoundation.a" "$CFOBJ/CFBridging.o"

echo "C6-CF: relinking CoreFoundation (A8 class re-exports)"
sh "$HERE/A8-build-cf.sh"

echo "C6-CF: verifying exported symbol contract"
FW="$CFOBJ/CoreFoundation.framework/Versions/A/CoreFoundation"
if "$TOOLS/nm" -gU "$FW" | grep -q ' _NSMakeRange$'; then
    echo "C6-CF: FAIL: CF still exports NSMakeRange (Apple: Foundation.tbd only)"
    exit 1
fi
if ! "$TOOLS/nm" -gU "$FW" | grep -q ' _CFSetupFoundationBridging$'; then
    echo "C6-CF: FAIL: Foundation bridging entry point no longer exported"
    exit 1
fi
echo "C6-CF: PASS"
