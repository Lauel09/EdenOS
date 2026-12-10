#!/bin/sh
# Z6 helper: rebuild only the hfs.kext in this worktree (bmake port of Apple's
# Xcode kext build).  kbuild-safe.sh rebuilds the kernel but not Extensions,
# so this is needed to pick up Kernel/Extensions/hfs/Makefile changes.
set -eu
SRC=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
BUILD=${BUILD:-$SRC/../build}
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
# XNU EXPORT_HDRS in the build clone are keyed to the main source path (objdirs
# are source-path-dependent).  Point ROOT_SOURCE_DIR there so the kext's
# -I.../EXPORT_HDRS/osfmk resolves; .CURDIR (bmake -C) still selects OUR sources.
# In the main tree (not a wt/<ID>/ravynos worktree) the sources are $SRC itself.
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
  bmake -m "$SRC/BSD/share/mk" -j2 -C "$SRC/Kernel/Extensions/hfs" all \
  LDFLAGS="-nostdlib -Wl,-bundle -Wl,-undefined,dynamic_lookup -Wl,-kext -Wl,-segalign,0x1000 -L$SDK/usr/local/lib/kernel -lkmod -mmacos-version-min=10.15"

# Stage the rebuilt kext into both the SDK and sysroot so xnu-boot.sh picks it up.
for d in "$SDK/System/Library/Extensions" "$BUILD/sysroot/System/Library/Extensions"; do
  mkdir -p "$d"
  cp -fR "$SRC/Kernel/Extensions/hfs/hfs.kext" "$d/"
done
# The build above lands objects in the source dir (no objdir for $SRC).  Left
# there, bmake's .PATH finds them during `bmake world`, treats core/*.o as up
# to date, and links an empty objdir ("no such file: core/hfs_vfsops.o").
# The kext is already staged, so drop the in-source objects and depend files.
find "$SRC/Kernel/Extensions/hfs" \( -name '*.o' -o -name '.depend*' \) -type f -delete
echo "Z6-build-hfs: hfs.kext rebuilt and staged"
