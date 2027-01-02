#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2027
#
# Builds Kernel/xnu (XNU 12377) for one architecture.
#
# Usage: REPO=<checkout> BUILD=<build folder> SDK=<SDK to install headers into>
#        OBJ=<object folder> sh tools/kbuild-xnu.sh arm64|x86_64 [installhdrs|all]
#
# The kernel headers use Apple clang's type signature builtins, so the kernel is
# compiled with the Command Line Tools and the macOS SDK, not with the in-tree clang.
# "installhdrs" installs the kernel's headers into SDK; "all" also builds and
# installs the kernel. Nothing is written to the source tree.
set -eu
: "${REPO:?}" "${BUILD:?}" "${SDK:?}" "${OBJ:?}"
ARCH=${1:?usage: kbuild-xnu.sh arm64|x86_64 [installhdrs|all]}
GOAL=${2:-all}
KERNEL_CONFIG=${KERNEL_CONFIG:-RELEASE}
case "$ARCH" in
    arm64) CONFIGS="ARCH_CONFIGS=ARM64 MACHINE_CONFIGS=${MACHINE_CONFIG:-QEMU_VIRT}" ;;
    x86_64) CONFIGS="ARCH_CONFIGS=X86_64 MACHINE_CONFIGS=NONE" ;;
    *) echo "kbuild-xnu: unknown architecture: $ARCH" >&2; exit 2 ;;
esac
case "$GOAL" in installhdrs | all) ;; *) echo "kbuild-xnu: unknown goal: $GOAL" >&2; exit 2 ;; esac
[ "$(uname -s)" = Darwin ] || { echo "kbuild-xnu: needs a macOS host with the Command Line Tools" >&2; exit 1; }

# The top makefile exports settings for the in-tree toolchain; none of them may
# reach xnu's own makefiles.
unset MACOSX_DEPLOYMENT_TARGET SDKROOT CC CXX LD AS AR NM CFLAGS CXXFLAGS LDFLAGS \
    MACHINE MAKEFLAGS MFLAGS MAKELEVEL TARGET_ARCH ARCH_CONFIGS KERNEL_CONFIGS \
    LIPO STRIP LIBTOOL MIG MIGCOM IIG UNIFDEF CTFCONVERT CTFMERGE CTFINSERT 2>/dev/null || true
CLT=/Library/Developer/CommandLineTools
export DEVELOPER_DIR="$CLT"
XNU=$REPO/Kernel/xnu
TOOLS=$REPO/tools/xnu
HOSTSDK=$(xcrun --show-sdk-path)
AVAIL=$REPO/Developer/EdenOS.sdk/usr/local/libexec/availability.pl
VERSION=$(sed -n 1p "$XNU/config/MasterVersion")
GMAKE=$(command -v gmake) || { echo "kbuild-xnu: gmake is missing" >&2; exit 1; }
IIG_BIN=$BUILD/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin/iig
[ -x "$IIG_BIN" ] || IIG_BIN=/usr/bin/true
mkdir -p "$OBJ" "$SDK"

# An object folder made from another checkout has that checkout's paths in it.
if [ "$(cat "$OBJ/.srcroot" 2>/dev/null)" != "$XNU" ]; then
    rm -rf "${OBJ:?}"
    mkdir -p "$OBJ"
    printf '%s\n' "$XNU" > "$OBJ/.srcroot"
fi

XNU_WORK=$XNU
EDEN_SDKROOT=$REPO/Developer/EdenOS.sdk
RC_DARWIN_KERNEL_VERSION=$VERSION
KEXT_SYMBOLTOOL_REAL=$OBJ/SETUP/kextsymboltool/kextsymboltool
export XNU_WORK EDEN_SDKROOT RC_DARWIN_KERNEL_VERSION KEXT_SYMBOLTOOL_REAL
[ "$GOAL" = all ] && GOAL="all install"

# shellcheck disable=SC2086
exec "$GMAKE" -C "$XNU" MAKEJOBS=--jobs="${JOBS:-4}" \
    SDKROOT="$HOSTSDK" PLATFORM=MacOSX $CONFIGS KERNEL_CONFIGS="$KERNEL_CONFIG" \
    BUILD_LTO=0 BUILD_WERROR=0 DO_CTFMERGE=0 VERBOSE=NO \
    KEXT_CREATE_SYMBOL_SET="$TOOLS/kextsymboltool-filter.sh" \
    EDEN_EXPORT_FILTER="python3 -I $TOOLS/filter-exp.py $(xcrun -f nm)" \
    MIGCOM="$CLT/usr/libexec/migcom" MIG=/usr/bin/mig MIGCC=clang IIG="$IIG_BIN" \
    MAKE_SYMBOL_ALIASING="$TOOLS/symalias.sh" \
    AVAILABILITY_PL="$AVAIL" AVAILABILITY_PL_PATH="$AVAIL" \
    SRCROOT="$XNU" OBJROOT="$OBJ" DSTROOT="$SDK" SYMROOT="$OBJ/sym" $GOAL
