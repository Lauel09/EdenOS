#!/bin/sh
# A13: build the RavynVirtIOHID kext for arm64 and stage it into sysroot-arm64.
#
# The kext publishes IOHIKeyboard/IOHIPointing nubs for the QEMU virtio
# keyboard/tablet so IOHIDSystem can deliver events the Apple way. It is NOT
# added to the prelinked kernelcache: the /dev/fb evdev diagnostic path must
# own the virtio queue during those boots. Load it on demand with kextload.
#
# Usage: tools/tests/A13-build-hid.sh
# Exit: 0 PASS, 2 missing arm64 SDK/toolchain, 1 build/stage failure.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
SYSROOT=$BUILD/sysroot-arm64
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
COORD=$ROOT/../coord
KDIR=$ROOT/Kernel/Extensions/RavynVirtIOHID
OUT=$ROOT/out/A13
LOG=$OUT/hid-build.log
mkdir -p "$OUT"

[ -d "$SDK" ] || { echo "A13-build-hid: SKIP no arm64 SDK at $SDK" >&2; exit 2; }
[ -x "$TC/usr/bin/clang++" ] || { echo "A13-build-hid: SKIP toolchain missing" >&2; exit 2; }
[ -f "$SDK/usr/local/lib/kernel/libkmod.a" ] || {
    echo "A13-build-hid: SKIP $SDK/usr/local/lib/kernel/libkmod.a missing" >&2; exit 2; }

lock_acquire() {
    _deadline=$(( $(date +%s) + 900 ))
    until mkdir "$COORD/buildlock" 2>/dev/null; do
        [ "$(date +%s)" -lt "$_deadline" ] || {
            echo "A13-build-hid: FAIL buildlock busy >900s (owner: $(cat "$COORD/buildlock/owner" 2>/dev/null))" >&2
            exit 1
        }
        sleep 2
    done
    printf 'A13 %s A13-build-hid\n' "$$" > "$COORD/buildlock/owner"
    LOCKED=1
}
lock_release() { [ "${LOCKED:-0}" = 1 ] && rm -rf "$COORD/buildlock"; LOCKED=0; }
trap 'lock_release' EXIT INT TERM

clean_products() {
    find "$KDIR" \( -name '*.o' -o -name '.depend*' \) -type f -delete
    rm -f "$KDIR/kmod_info.c"
    rm -rf "$KDIR/RavynVirtIOHID.kext"
}

lock_acquire
clean_products
mkdir -p "$KDIR/RavynVirtIOHID.kext/Contents/MacOS"

echo "A13-build-hid: bmake RavynVirtIOHID (arm64)" | tee "$LOG"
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
  bmake -m "$ROOT/BSD/share/mk" -j2 -C "$KDIR" all >>"$LOG" 2>&1 || {
    echo "A13-build-hid: FAIL bmake (log $LOG)" >&2
    clean_products
    exit 1
}

KEXT=$KDIR/RavynVirtIOHID.kext
BIN=$KEXT/Contents/MacOS/RavynVirtIOHID
[ -f "$BIN" ] || { echo "A13-build-hid: FAIL no binary" >&2; clean_products; exit 1; }
file "$BIN" | grep -q arm64 || { echo "A13-build-hid: FAIL not arm64: $(file "$BIN")" >&2; clean_products; exit 1; }

# Deliberately NOT under System/Library/Extensions: kcgen scans that whole
# directory, and this kext must not own the virtio queue during /dev/fb
# evdev boots. Load it explicitly with kextload from the staging path.
mkdir -p "$SYSROOT/usr/local/share/A13"
rm -rf "$SYSROOT/usr/local/share/A13/RavynVirtIOHID.kext"
cp -Rf "$KEXT" "$SYSROOT/usr/local/share/A13/"

# Symbols the loader must resolve against IOHIDFamily/kernel.
for sym in _start _stop RavynVirtIOHID RavynVirtIOKeyboard RavynVirtIOPointing; do
    "$TC/usr/bin/nm" -g "$BIN" 2>/dev/null | grep -q " $sym\$" || {
        echo "A13-build-hid: WARN symbol $sym not global (may still be resolved dynamically)" | tee -a "$LOG"
    }
done
"$TC/usr/bin/clang" -w -O0 --target=aarch64-apple-darwin -mmacos-version-min=10.15 --sysroot="$SDK" \
    -F"$SDK/System/Library/Frameworks" \
    -o "$OUT/A13-kextload" "$ROOT/tools/tests/A13-kextload.c" \
    -framework IOKit -framework CoreFoundation -L"$SDK/usr/lib" -lSystem ||
    { echo "A13-build-hid: FAIL A13-kextload build" >&2; exit 1; }
cp -f "$OUT/A13-kextload" "$SYSROOT/usr/local/bin/A13-kextload"
chmod 755 "$SYSROOT/usr/local/bin/A13-kextload"
echo "A13-build-hid: staged $(cd "$SYSROOT/usr/local/share/A13" && ls -d RavynVirtIOHID.kext) $(file -b "$BIN")" | tee -a "$LOG"
clean_products
echo "A13-build-hid: PASS"
