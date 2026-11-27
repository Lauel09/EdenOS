#!/bin/sh
# D3 helper: rebuild only IOACPIFamily.kext in this worktree.  kbuild-safe.sh
# rebuilds Kernel/xnu but not Extensions; the max_cpus fix lives in ravyn's
# ACPICPU.cpp, so this kext must be rebuilt and staged separately (same pattern
# as tools/tests/Z6-build-hfs.sh).
set -eu
SRC=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
BUILD=${BUILD:-$SRC/../build}
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
# XNU EXPORT_HDRS in the build clone are keyed to the main source path.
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
  bmake -m "$SRC/BSD/share/mk" -j2 -C "$SRC/Kernel/Extensions/IOACPIFamily" all \
  LDFLAGS="-nostdlib -Wl,-bundle -Wl,-undefined,dynamic_lookup -Wl,-kext -Wl,-segalign,0x1000 -L$SDK/usr/local/lib/kernel -lkmod -mmacos-version-min=10.15"

for d in "$SDK/System/Library/Extensions" "$BUILD/sysroot/System/Library/Extensions"; do
  mkdir -p "$d"
  cp -fR "$SRC/Kernel/Extensions/IOACPIFamily/IOACPIFamily.kext" "$d/"
done
# bmake has no objdir for this source path: drop in-source objects before a
# future `bmake world` can find them through .PATH (PROGRESS.md gotcha).
find "$SRC/Kernel/Extensions/IOACPIFamily" \( -name '*.o' -o -name '.depend*' \) -type f -delete
echo "D3-build-ioacpi: IOACPIFamily.kext rebuilt and staged"
