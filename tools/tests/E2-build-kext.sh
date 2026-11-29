#!/bin/sh
# E2 helper: rebuild one kext in this worktree and stage it into both the SDK
# and the guest sysroot.  kbuild-safe.sh rebuilds the kernel but not Extensions.
# Usage: E2-build-kext.sh RavynAHCIPort|msdosfs
set -eu
KEXT=${1:?usage: E2-build-kext.sh KEXT}
SRC=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
BUILD=${BUILD:-$SRC/../build}
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS.sdk
# XNU EXPORT_HDRS in the build clone are keyed to the main source path.
MAIN_SRC=$(CDPATH= cd -- "$SRC/../../../ravynos" 2>/dev/null && pwd || echo "$SRC")

KDIR="$SRC/Kernel/Extensions/$KEXT"
[ -d "$KDIR" ] || { echo "E2-build-kext: no such kext $KEXT" >&2; exit 1; }
# bmake does not rebuild on header/CFLAGS changes: drop this component's
# objects so the changed source is actually compiled.
find "$KDIR" \( -name '*.o' -o -name '.depend*' \) -type f -delete
rm -rf "$KDIR/$KEXT.kext"
# -j2 runs the bundle-directory and Info.plist targets in parallel; create the
# directory first so sed never races the mkdir rule.
mkdir -p "$KDIR/$KEXT.kext/Contents/MacOS"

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
  bmake -m "$SRC/BSD/share/mk" -j2 -C "$KDIR" all \
  LDFLAGS="-nostdlib -Wl,-bundle -Wl,-undefined,dynamic_lookup -Wl,-kext -Wl,-segalign,0x1000 -L$SDK/usr/local/lib/kernel -lkmod -mmacos-version-min=10.15"

for d in "$SDK/System/Library/Extensions" "$BUILD/sysroot/System/Library/Extensions"; do
  mkdir -p "$d"
  cp -fR "$KDIR/$KEXT.kext" "$d/"
done
# Never leave build products in the source tree (.PATH would find them).
find "$KDIR" \( -name '*.o' -o -name '.depend*' -o -name 'kmod_info.c' \) -type f -delete
rm -rf "$KDIR/$KEXT.kext"
echo "E2-build-kext: $KEXT.kext rebuilt and staged"
