#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
# B82 build: arm64 /usr/bin/security and the B82 probe into the lane sysroot.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
case "$ROOT" in
*/wt/*) PARENT=$(dirname "$(dirname "$ROOT")") ;;
*) PARENT=$(dirname "$ROOT") ;;
esac
BUILD=$(CDPATH= cd -- "$PARENT/build" && pwd -P)
COORD=$PARENT/coord
OUT=$ROOT/out/B82
LANE=B82
LANE_SYSROOT=${SYSROOT_DIR:-$BUILD/sysroot-$LANE}
AOBJDIR=${MAKEOBJDIRPREFIX:-$BUILD/out/arm64-obj-$LANE}
SDK=${RAVYN_SDKROOT:-$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk}
if [ ! -e "$SDK/usr/lib/libSystem.tbd" ]; then
	SDK=
	for d in "$BUILD"/out/arm64-obj-*/sdk/ravynOS-arm64.sdk; do
		[ -e "$d/usr/lib/libSystem.tbd" ] && { SDK=$d; break; }
	done
fi
[ -n "$SDK" ] || { echo "B82-build: no arm64 SDK (set RAVYN_SDKROOT)" >&2; exit 1; }
mkdir -p "$OUT" "$AOBJDIR"

LOCK=$COORD/buildlock
lock() {
	_deadline=$(( $(date +%s) + 900 ))
	until mkdir "$LOCK" 2>/dev/null; do
		[ "$(date +%s)" -lt "$_deadline" ] || { echo "B82-build: buildlock busy >900s" >&2; exit 1; }
		sleep 3
	done
	printf 'B82 %s B82-build\n' "$$" > "$LOCK/owner"
}
unlock() { rm -rf "$LOCK"; }
trap unlock EXIT

lock
[ -d "$LANE_SYSROOT" ] || cp -cR "$BUILD/sysroot-arm64" "$LANE_SYSROOT"

VARS="ROOT_SOURCE_DIR ROOT_BINARY_DIR TARGET_ARCH ARCH_CONFIGS KERNEL_CONFIGS \
PROD_VERSION PROD_FAMILY DEVEL DARWIN_VERSION LLVM_VERSION_MAJOR \
LLVM_VERSION_MINOR LLVM_VERSION_PATCH LLVM_VERSION PROD_MAJOR PROD_MINOR \
PROD_PATCH DARWIN_MAJOR DARWIN_MINOR DARWIN_PATCH MACOS_VERSION_MIN \
MACOSX_DEPLOYMENT_TARGET RUNTIME_SPEC_PATH OPSYS MACHINE BuildArch CpuArch \
XNU_SOURCE_DIR KEXT_SOURCE_DIR SDK_SOURCE_DIR PLATFORM_SOURCE_DIR \
TARGET_TRIPLE TOOLCHAIN TOOLS SRCTOP OBJTOP SRCROOT OBJROOT \
MK_UNIFIED_OBJDIR HOST_CC HOST_CXX HOST_LD"
set --
export SUBDIR=""
export TARGET_ARCH=arm64
for v in $VARS; do
	val=$(env -u SUBDIR bmake TARGET_ARCH=arm64 ROOT_BINARY_DIR="$BUILD" OBJTOP="$BUILD" -V "$v" 2>/dev/null || true)
	[ -n "$val" ] && set -- "$@" "$v=$val"
done
unset SUBDIR
export "$@"
export RAVYN_SDKROOT=$SDK SYSROOT_DIR=$LANE_SYSROOT
export MK_SYSROOT=yes SYSROOT=$SDK MK_TESTS=no
export CFLAGS_LAST="-mmacos-version-min=$MACOS_VERSION_MIN -Wno-nullability-completeness -Wno-incompatible-sysroot"
export AOBJDIR
export MAKEOBJDIR='${AOBJDIR}${.CURDIR}'
export MAKESYSPATH=$ROOT/BSD/share/mk
export LD="$TOOLS/ld64" HOST_LD="$TOOLS/ld64" AR="$TOOLS/ar"
mkdir -p "$AOBJDIR/tools"
printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s" --target=aarch64-apple-darwin "$@"\n' "$TOOLS/clang" > "$AOBJDIR/tools/clang-arm64"
chmod +x "$AOBJDIR/tools/clang-arm64"
export CC=$AOBJDIR/tools/clang-arm64
unset MACOSX_DEPLOYMENT_TARGET

bmake -m "$ROOT/BSD/share/mk" -C "$ROOT/BSD/usr.bin/security" -j2 all
mkdir -p "$LANE_SYSROOT/usr/local/bin"
cp -f "$ROOT/tools/tests/B82-security-probe.sh" "$LANE_SYSROOT/usr/local/bin/"
unlock
trap - EXIT

for f in "$LANE_SYSROOT/usr/bin/security" "$LANE_SYSROOT/usr/local/bin/B82-security-probe.sh"; do
	[ -f "$f" ] || { echo "B82-build: FAIL missing $f" >&2; exit 1; }
	echo "B82-build: $f $(shasum -a 256 "$f" | cut -d' ' -f1)"
done
echo "B82-build: OK"
