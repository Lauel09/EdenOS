#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
SYSROOT=$BUILD/sysroot-arm64
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
COORD=$ROOT/../coord
KDIR=$ROOT/Kernel/IOKitUser
OUT=$ROOT/out/W2
LOG=$OUT/iokit-build.log
mkdir -p "$OUT"

[ -d "$SDK" ] || { echo "w2-build-iokit: SKIP no arm64 SDK" >&2; exit 2; }
[ -x "$TC/usr/bin/clang++" ] || { echo "w2-build-iokit: SKIP toolchain" >&2; exit 2; }

deadline=$(( $(date +%s) + 1800 ))
until mkdir "$COORD/buildlock" 2>/dev/null; do
    [ "$(date +%s)" -lt "$deadline" ] || { echo "w2-build-iokit: FAIL lock busy" >&2; exit 1; }
    sleep 2
done
printf 'W2 %s w2-build-iokit\n' "$$" > "$COORD/buildlock/owner"
trap 'rm -rf "$COORD/buildlock"' EXIT INT TERM

WRAPDIR=$BUILD/out/arm64-obj/tools
mkdir -p "$WRAPDIR"
printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s/usr/bin/clang" --target=aarch64-apple-darwin "$@"\n' "$TC" > "$WRAPDIR/clang-arm64"
printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s/usr/bin/clang++" --target=aarch64-apple-darwin "$@"\n' "$TC" > "$WRAPDIR/clang++-arm64"
chmod +x "$WRAPDIR/clang-arm64" "$WRAPDIR/clang++-arm64"

echo "w2-build-iokit: bmake IOKitUser (arm64)" | tee "$LOG"
export ROOT_SOURCE_DIR="$ROOT" SRCROOT="$ROOT" SRCTOP="$ROOT"
export ROOT_BINARY_DIR="$BUILD"
export RAVYN_SDKROOT="$SDK" SYSROOT_DIR="$SYSROOT"
export TOOLCHAIN="$TC" TOOLS="$TC/usr/bin"
export CC="$WRAPDIR/clang-arm64" CXX="$WRAPDIR/clang++-arm64"
export AR="$TC/usr/bin/ar" NM="$TC/usr/bin/nm" LD="$TC/usr/bin/ld64"
export MIGCOM="$TC/usr/libexec/migcom" MIG="$TC/usr/bin/mig" IIG="$TC/usr/bin/iig"
export UNIFDEF="$TC/usr/bin/unifdef"
export MACOS_VERSION_MIN=10.15 KERNEL_CONFIGS=RELEASE ARCH_CONFIGS=ARM64
export TARGET_ARCH=arm64
bmake -m "$ROOT/BSD/share/mk" -C "$KDIR" MAKEOBJDIRPREFIX="$BUILD/out/arm64-obj" obj >>"$LOG" 2>&1 &&
  bmake -m "$ROOT/BSD/share/mk" -j2 -C "$KDIR" MAKEOBJDIRPREFIX="$BUILD/out/arm64-obj" all >>"$LOG" 2>&1 ||
  { echo "w2-build-iokit: FAIL bmake (log $LOG)" >&2; exit 1; }

BIN=$SYSROOT/System/Library/Frameworks/IOKit.framework/Versions/A/IOKit
[ -f "$BIN" ] || { echo "w2-build-iokit: FAIL no IOKit binary staged" >&2; exit 1; }
"$TC/usr/bin/nm" -g "$BIN" | grep -q '_IOHIDEventSystemClientCreateWithType' ||
  { echo "w2-build-iokit: FAIL client symbols missing" >&2; exit 1; }
"$TC/usr/bin/nm" -g "$BIN" | grep -q '_IOHIDEventGetIntegerValue' ||
  { echo "w2-build-iokit: FAIL event symbols missing" >&2; exit 1; }
echo "w2-build-iokit: staged $(file -b "$BIN")" | tee -a "$LOG"
echo "w2-build-iokit: PASS"
