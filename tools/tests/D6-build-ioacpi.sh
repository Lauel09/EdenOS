#!/bin/sh
# D6 leg 2: rebuild only IOACPIFamily.kext from this worktree and stage it.
# kbuild-safe.sh rebuilds the kernel but not Extensions; kext sources must be
# built here.  EXPORT_HDRS in the build clone are keyed to the main source
# path, so ROOT_SOURCE_DIR points there while bmake -C selects our sources.
set -eu
SRC=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
BUILD=${BUILD:-$SRC/../build}
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
MAIN_SRC=$(CDPATH= cd -- "$SRC/../../../ravynos" 2>/dev/null && pwd || echo "$SRC")

env \
  ROOT_SOURCE_DIR="$MAIN_SRC" SRCROOT="$MAIN_SRC" SRCTOP="$MAIN_SRC" \
  ROOT_BINARY_DIR="$BUILD" \
  RAVYN_SDKROOT="$SDK" SYSROOT_DIR="$BUILD/sysroot" \
  TOOLCHAIN="$TC" TOOLS="$TC/usr/bin" \
  CC="$TC/usr/bin/clang" CXX="$TC/usr/bin/clang++" \
  AR="$TC/usr/bin/ar" NM="$TC/usr/bin/nm" LD="$TC/usr/bin/ld64" \
  MIGCOM="$TC/usr/libexec/migcom" MIG="$TC/usr/bin/mig" IIG="$TC/usr/bin/iig" \
  UNIFDEF="$TC/usr/bin/unifdef" \
  MACOS_VERSION_MIN=10.15 KERNEL_CONFIGS=RELEASE ARCH_CONFIGS=X86_64 \
  MAKEOBJDIRPREFIX="$BUILD" \
  bmake -m "$SRC/BSD/share/mk" -j2 -C "$SRC/Kernel/Extensions/IOACPIFamily" all

for d in "$SDK/System/Library/Extensions" "$BUILD/sysroot/System/Library/Extensions"; do
  mkdir -p "$d"
  cp -fR "$SRC/Kernel/Extensions/IOACPIFamily/IOACPIFamily.kext" "$d/"
done
# bmake leaves objects in the source dir; .PATH would find them on a later
# world link.  The kext is staged, so remove them here.
find "$SRC/Kernel/Extensions/IOACPIFamily" \( -name '*.o' -o -name '.depend*' \) -type f -delete
rm -f "$SRC/Kernel/Extensions/IOACPIFamily/kmod_info.c"
rm -rf "$SRC/Kernel/Extensions/IOACPIFamily/IOACPIFamily.kext"
echo "D6-build-ioacpi: IOACPIFamily.kext rebuilt and staged"
