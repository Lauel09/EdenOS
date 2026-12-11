#!/bin/bash
# X4 helper: build CommonCrypto.dylib + relink libSystem.B (with the
# LC_REEXPORT_DYLIB) in the PRIVATE build dir only.  Never touches $RT/build.
# Objdirs are keyed by the ORIGINAL source path (see w5-build-libsystem.sh).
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

# The first full build deletes the seeded macOS libSystem TBD stubs after
# linking the umbrella; restore them so -lSystem resolves at link time.
# tbd-backup (when a sprint setup created it) holds the same host-SDK stubs;
# fall back to the host SDK directly when it is absent.
SDK_LIB="$RAVYN_SDKROOT/usr/lib"
HOST_SDK=/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk
BTD="$ROOT/../build/tbd-backup"
for t in libSystem.tbd libSystem.B.tbd; do
    [ -f "$SDK_LIB/$t" ] || cp -f "$BTD/$t" "$SDK_LIB/$t" 2>/dev/null || \
        cp -f "$HOST_SDK/usr/lib/$t" "$SDK_LIB/$t"
done

# Apple SDK .tbd: /usr/lib/system/libcommonCrypto.dylib, parent umbrella
# System, re-exported by libSystem.B.  Seed it so -lSystem's re-export
# resolves the CC_SHA* names at link time (host SDK is ground truth).
mkdir -p "$SDK_LIB/system"
[ -f "$SDK_LIB/system/libcommonCrypto.tbd" ] || \
    cp -f "$HOST_SDK/usr/lib/system/libcommonCrypto.tbd" "$SDK_LIB/system/"

echo "X4: building libcommonCrypto.dylib"
# bsd.auto.obj maps an empty SUBDIR back onto .CURDIR, so without an explicit
# MAKEOBJDIR every target (including libcommonCrypto.{a,dylib}) is written into
# the source tree and shows up as untracked.  Force a private objdir; all
# products then land in ${.OBJDIR} as the Makefile's rules already specify.
export MAKEOBJDIR="$ROOT_BINARY_DIR/obj/CommonCrypto"
mkdir -p "$MAKEOBJDIR"
cd "$ROOT/Libraries/Libsystem/CommonCrypto"
env -u SUBDIR bmake -m "$ROOT/BSD/share/mk" -j2 all

echo "X4: relinking libSystem.B with re-export of libcommonCrypto"
cd "$ROOT"
sh tools/tests/X4-relink-libsystem.sh

echo "X4: CommonCrypto build + libSystem.B relink OK"
