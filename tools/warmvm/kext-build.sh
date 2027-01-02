#!/bin/sh
# Build EdenVirtIOConsole for arm64 and stage it into sysroot-arm64.
# Usage: tools/warmvm/kext-build.sh [--no-install]
# Holds coord/buildlock around the build and the sysroot write.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
SYSROOT=$BUILD/sysroot-arm64
SDK="$( (CDPATH= cd -P -- "$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-arm64.sdk/usr/include" 2>/dev/null && cd ../.. && pwd -P) || echo "$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk")"
TC=$BUILD/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain
COORD=$ROOT/../coord
KDIR=$ROOT/Kernel/Extensions/EdenVirtIOConsole
OUT=$ROOT/out/H3
LOG=$OUT/kext-build.log
mkdir -p "$OUT"

[ -d "$SDK" ] || { echo "kext-build: SKIP no arm64 SDK at $SDK" >&2; exit 2; }

lock_acquire() {
    _deadline=$(( $(date +%s) + 900 ))
    until mkdir "$COORD/buildlock" 2>/dev/null; do
        [ "$(date +%s)" -lt "$_deadline" ] || {
            echo "kext-build: FAIL buildlock busy >900s (owner: $(cat "$COORD/buildlock/owner" 2>/dev/null))" >&2
            exit 1
        }
        sleep 2
    done
    printf 'H3 %s kext-build\n' "$$" > "$COORD/buildlock/owner"
    LOCKED=1
}
lock_release() { [ "${LOCKED:-0}" = 1 ] && rm -rf "$COORD/buildlock"; LOCKED=0; }
trap 'lock_release' EXIT INT TERM

clean_products() {
    find "$KDIR" \( -name '*.o' -o -name '.depend*' \) -type f -delete
    rm -f "$KDIR/kmod_info.c"
    rm -rf "$KDIR/EdenVirtIOConsole.kext"
}

lock_acquire
clean_products
mkdir -p "$KDIR/EdenVirtIOConsole.kext/Contents/MacOS"

echo "kext-build: bmake EdenVirtIOConsole (arm64)" | tee "$LOG"
env \
  ROOT_SOURCE_DIR="$ROOT" SRCROOT="$ROOT" SRCTOP="$ROOT" \
  ROOT_BINARY_DIR="$BUILD" \
  EDEN_SDKROOT="$SDK" SYSROOT_DIR="$SYSROOT" \
  TOOLCHAIN="$TC" TOOLS="$TC/usr/bin" \
  CC="$TC/usr/bin/clang" CXX="$TC/usr/bin/clang++" \
  AR="$TC/usr/bin/ar" NM="$TC/usr/bin/nm" LD="$TC/usr/bin/ld64" \
  MIGCOM="$TC/usr/libexec/migcom" MIG="$TC/usr/bin/mig" IIG="$TC/usr/bin/iig" \
  UNIFDEF="$TC/usr/bin/unifdef" \
  MACOS_VERSION_MIN=10.15 KERNEL_CONFIGS=RELEASE ARCH_CONFIGS=ARM64 \
  TARGET_ARCH=arm64 MAKEOBJDIRPREFIX="$BUILD/out/arm64-obj" \
  bmake -m "$ROOT/BSD/share/mk" -j2 -C "$KDIR" all >>"$LOG" 2>&1 || {
    echo "kext-build: FAIL bmake (log $LOG)" >&2
    clean_products
    exit 1
}

KEXT=$KDIR/EdenVirtIOConsole.kext
BIN=$KEXT/Contents/MacOS/EdenVirtIOConsole
[ -f "$BIN" ] || { echo "kext-build: FAIL no binary" >&2; clean_products; exit 1; }
file "$BIN" | grep -q arm64 || { echo "kext-build: FAIL not arm64: $(file "$BIN")" >&2; clean_products; exit 1; }

if [ "${1:-}" != "--no-install" ]; then
    mkdir -p "$SYSROOT/System/Library/Extensions"
    rm -rf "$SYSROOT/System/Library/Extensions/EdenVirtIOConsole.kext"
    cp -Rf "$KEXT" "$SYSROOT/System/Library/Extensions/"
    echo "kext-build: staged $SYSROOT/System/Library/Extensions/EdenVirtIOConsole.kext sha256 $(shasum -a 256 "$BIN" | cut -d' ' -f1)" | tee -a "$LOG"
fi
clean_products
echo "kext-build: PASS"
