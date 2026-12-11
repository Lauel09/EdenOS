#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
SYSROOT=$BUILD/sysroot-arm64
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
COORD=$ROOT/../coord
KDIR=$ROOT/Kernel/Extensions/IOHIDFamily
OUT=$ROOT/out/A13
LOG=$OUT/iohid-build.log
mkdir -p "$OUT"

[ -d "$SDK" ] || { echo "A13-build-iohid: SKIP no arm64 SDK" >&2; exit 2; }
[ -x "$TC/usr/bin/clang++" ] || { echo "A13-build-iohid: SKIP toolchain" >&2; exit 2; }
[ -f "$SDK/usr/local/lib/kernel/libkmod.a" ] || { echo "A13-build-iohid: SKIP libkmod" >&2; exit 2; }

deadline=$(( $(date +%s) + 900 ))
until mkdir "$COORD/buildlock" 2>/dev/null; do
    [ "$(date +%s)" -lt "$deadline" ] || { echo "A13-build-iohid: FAIL lock busy" >&2; exit 1; }
    sleep 2
done
printf 'A13 %s A13-build-iohid\n' "$$" > "$COORD/buildlock/owner"
trap 'rm -rf "$COORD/buildlock"' EXIT INT TERM

echo "A13-build-iohid: bmake IOHIDFamily (arm64)" | tee "$LOG"
env \
  ROOT_SOURCE_DIR="$ROOT" SRCROOT="$ROOT" SRCTOP="$ROOT" \
  ROOT_BINARY_DIR="$BUILD" \
  RAVYN_SDKROOT="$SDK" SYSROOT_DIR="$SYSROOT" \
  TOOLCHAIN="$TC" TOOLS="$TC/usr/bin" \
  CC="$TC/usr/bin/clang" CXX="$TC/usr/bin/clang++" \
  AR="$TC/usr/bin/ar" NM="$TC/usr/bin/nm" LD="$TC/usr/bin/ld64" \
  MIGCOM="$TC/usr/libexec/migcom" MIG="$TC/usr/bin/mig" IIG="$TC/usr/bin/iig" \
  UNIFDEF="$TC/usr/bin/unifdef" \
  MACOS_VERSION_MIN=10.15 KERNEL_CONFIGS=RELEASE ARCH_CONFIGS=ARM64 \
  TARGET_ARCH=arm64 MAKEOBJDIRPREFIX="$BUILD/out/arm64-obj" \
  bmake -m "$ROOT/BSD/share/mk" -j2 -C "$KDIR" all >>"$LOG" 2>&1 ||
  { echo "A13-build-iohid: FAIL bmake (log $LOG)" >&2; exit 1; }

KEXT=$KDIR/IOHIDFamily.kext
BIN=$KEXT/Contents/MacOS/IOHIDFamily
[ -f "$BIN" ] || { echo "A13-build-iohid: FAIL no binary" >&2; exit 1; }
"$TC/usr/bin/nm" -g "$BIN" | grep -q 'IOHIPointing10gMetaClass' ||
  { echo "A13-build-iohid: FAIL IOHIPointing not linked" >&2; exit 1; }
mkdir -p "$SYSROOT/System/Library/Extensions"
rm -rf "$SYSROOT/System/Library/Extensions/IOHIDFamily.kext"
cp -Rf "$KEXT" "$SYSROOT/System/Library/Extensions/"
echo "A13-build-iohid: staged IOHIDFamily.kext $(file -b "$BIN")" | tee -a "$LOG"

rm -rf "$KDIR/IOHIDFamily.kext" "$KDIR/IOHIDSystem/IOHIDSystem.kext"
rm -f "$KDIR/kmod_info.c" "$KDIR/IOHIDSystem/kmod_info.c"
echo "A13-build-iohid: PASS"
