#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
#
# Builds the latest bootable EdenOS desktop image from this checkout.
#
# Usage: tools/build-image.sh [arm64|amd64] [options]
#   arm64            disk image for QEMU (default on Apple silicon)
#   amd64            USB stick image for a PC (default elsewhere)
#   --out DIR        where to put the image (default ../build/images/<arch>)
#   --full           also rebuild outside libraries (WebKit, Swift, LLVM; slow)
#   --no-build       only pack what is already built
#   -h, --help       show this text
#
# Only what changed is compiled again. Logs: DIR/build.log and DIR/image.log.
set -eu

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd -P)
BUILD="${EDEN_BUILD_DIR:-$(CDPATH= cd -- "$ROOT/../build" && pwd -P)}"
ARCH= OUT= COMPILE=1 FULL=0

die() { echo "build-image: $*" >&2; exit 1; }
usage() { sed -n '/^# Builds/,/^# Only/p' "$0" | sed 's/^# \{0,1\}//'; }

while [ $# -gt 0 ]; do
    case "$1" in
        arm64|aarch64) ARCH=arm64; shift ;;
        amd64|x86_64)  ARCH=amd64; shift ;;
        --out)         [ $# -ge 2 ] || die "--out needs a folder"; OUT=$2; shift 2 ;;
        --full)        FULL=1; shift ;;
        --no-build)    COMPILE=0; shift ;;
        -h|--help)     usage; exit 0 ;;
        *)             die "unknown option '$1' (see --help)" ;;
    esac
done
if [ -z "$ARCH" ] && [ -n "${TARGET_ARCH:-}" ]; then
    case "$TARGET_ARCH" in arm64|aarch64) ARCH=arm64 ;; amd64|x86_64) ARCH=amd64 ;; esac
fi
if [ -z "$ARCH" ]; then
    # audit:allow (CLI default when neither positional arg nor TARGET_ARCH is set)
    case "$(uname -m)" in arm64|aarch64) ARCH=arm64 ;; *) ARCH=amd64 ;; esac
fi
[ "$ARCH" = arm64 ] && PRESET=arm64 || PRESET=x86_64
OUT="${OUT:-$BUILD/images/$ARCH}"
mkdir -p "$OUT"
OUT=$(CDPATH= cd -- "$OUT" && pwd -P)
SYSROOT="$BUILD/sysroot-$ARCH"

run() { # LOG COMMAND...
    _log=$1; shift
    "$@" >> "$_log" 2>&1 && return 0
    echo "build-image: failed: $*" >&2
    grep -aE '^FAILED|(fatal )?error: |Undefined symbols|MISSING LIBS|\*\*\*' "$_log" | head -8 >&2 || true
    echo "build-image: full log: $_log" >&2
    exit 1
}

# EdenOS's own code; the outside libraries are in the "desktop-base" target.
OWN="eden-frameworks eden-harmony-shell-ui eden-app-pulse eden-app-beacon
eden-app-system-information eden-app-terminal eden-app-system-settings eden-app-atlas eden-ipconfigd
eden-ifnamer eden-mdnsresponder eden-fseventsd
eden-usernoted eden-coreaudiod eden-loginwindow eden-dock eden-systemuiserver
eden-reportcrash eden-login"
[ "$ARCH" = arm64 ] && OWN="$OWN eden-kernelcache" || OWN="$OWN eden-kernel-amd64"

# The CMake targets do not cover the amd64 drivers, SkyLightServer or hidd, so build them here.
SDKS="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs"
OBJ="$BUILD/obj-image-$ARCH"
if [ "$ARCH" = arm64 ]; then
    SDK="$SDKS/EdenOS-arm64.sdk" TARGET=aarch64-apple-darwin BSDARCH=arm64 SAFE=
    [ -d "$SDK" ] || SDK="$SDKS/ravynOS-arm64.sdk"
else
    SDK="$SDKS/EdenOS-amd64.sdk" TARGET=x86_64-apple-darwin BSDARCH=x86_64
    SAFE="-march=penryn -mno-avx -mno-avx2 -mno-fma" # user programs must run without AVX
fi

make_tools() {
    mkdir -p "$OBJ/tools"
    for _t in clang clang++; do
        printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec ccache "%s" --target=%s "$@"\n' \
            "$BUILD/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin/$_t" \
            "$TARGET" > "$OBJ/tools/$_t"
        chmod +x "$OBJ/tools/$_t"
    done
}

build_folder() { # FOLDER [CFLAGS]
    env MAKESYSPATH="$ROOT/BSD/share/mk" CCACHE_DIR="${CCACHE_DIR:-$BUILD/ccache}" CFLAGS="${2:-}" \
        CC="$OBJ/tools/clang" CXX="$OBJ/tools/clang++" TARGET_CLANG="$OBJ/tools/clang" \
        bmake -C "$ROOT" -j6 TARGET_ARCH="$BSDARCH" ROOT_BINARY_DIR="$BUILD" \
        SYSROOT_DIR="$SYSROOT" MAKEOBJDIRPREFIX="$OBJ/obj" EDEN_SDKROOT="$SDK" \
        HOST_CC=/usr/bin/clang HOST_CXX=/usr/bin/clang++ \
        LLVM_VERSION_MAJOR=17 LLVM_VERSION_MINOR=0 LLVM_VERSION_PATCH=6 LLVM_VERSION=17.0.6 \
        SKIP_STAGE_DEPS=1 TOP_SUBDIR="$1" all
}

build_hidd() {
    _src="$ROOT/Kernel/Extensions/IOHIDFamily/hidd"
    # shellcheck disable=SC2086
    CCACHE_DIR="${CCACHE_DIR:-$BUILD/ccache}" "$OBJ/tools/clang" --sysroot="$SDK" $SAFE \
        -mmacos-version-min=10.15 -w -O2 -I"$ROOT/Kernel/IOKitUser/hid.subproj" \
        -o "$OBJ/hidd" "$_src/eden-hidd.c" -framework IOKit -framework CoreFoundation \
        -L"$SDK/usr/lib" -lSystem -lpthread &&
        codesign -s - --pagesize 4096 --entitlements "$_src/hidd-Entitlements.plist" --force "$OBJ/hidd" &&
        cp -f "$OBJ/hidd" "$SYSROOT/usr/libexec/hidd"
}

build_laptop_log() {
    _src="$ROOT/tools/laptop-log/eden-laptop-log.c"
    # shellcheck disable=SC2086
    CCACHE_DIR="${CCACHE_DIR:-$BUILD/ccache}" "$OBJ/tools/clang" --sysroot="$SDK" $SAFE \
        -mmacos-version-min=10.15 -Wall -Wextra -O2 -I"$ROOT/BSD/include/apple" \
        -o "$OBJ/eden-laptop-log" "$_src" -framework IOKit -framework CoreFoundation \
        -L"$SDK/usr/lib" -lSystem &&
        codesign -s - --pagesize 4096 --force "$OBJ/eden-laptop-log" &&
        mkdir -p "$SYSROOT/usr/libexec" "$SYSROOT/System/Library/LaunchDaemons" &&
        cp -f "$OBJ/eden-laptop-log" "$SYSROOT/usr/libexec/eden-laptop-log" &&
        cp -f "$ROOT/SystemLibrary/LaunchDaemons/org.edenos.laptop-log.plist" \
            "$SYSROOT/System/Library/LaunchDaemons/org.edenos.laptop-log.plist" &&
        mkdir -p "$SYSROOT/usr/local/bin" &&
        cp -f "$ROOT/tools/laptop-log/eden-laptop-diag.sh" "$SYSROOT/usr/local/bin/eden-laptop-diag" &&
        chmod 755 "$SYSROOT/usr/local/bin/eden-laptop-diag"
}

cd "$ROOT"
if [ "$COMPILE" = 1 ]; then
    echo "[1/3] Compiling the $ARCH desktop (log: $OUT/build.log)"
    : > "$OUT/build.log"
    # Foundation refuses to link without its Swift part once the sysroot has the Swift library.
    if [ -f "$SYSROOT/usr/lib/swift/libswiftFoundation.dylib" ] &&
        [ ! -f "$BUILD/obj-swift-foundation-$ARCH/libswiftFoundationPayload.a" ]; then
        run "$OUT/build.log" env EDEN_SDKROOT="$SDK" bash tools/build-swift-foundation-overlay.sh --arch "$ARCH"
    fi
    run "$OUT/build.log" cmake --preset "$PRESET"
    # A first build has no outside libraries yet, so it is always a full one.
    [ -e "$BUILD/ninja-$PRESET/stamps/swift-appkit-overlay.stamp" ] || FULL=1
    # WebKit is built for both arm64 and amd64.
    [ -e "$SYSROOT/usr/lib/libWPEWebKit-2.0.dylib" ] || FULL=1
    [ "$FULL" = 0 ] || OWN="$OWN desktop-base"
    # shellcheck disable=SC2086
    run "$OUT/build.log" cmake --build --preset "$PRESET" --target $OWN
    # CMake adds the Swift frameworks only once the Swift runtime is in the sysroot.
    if [ "$FULL" = 1 ]; then
        run "$OUT/build.log" cmake --preset "$PRESET"
        run "$OUT/build.log" cmake --build --preset "$PRESET" --target $OWN
    fi
    if [ "$FULL" = 1 ]; then
        run "$OUT/build.log" cmake --build --preset "$PRESET" --target eden-swiftui
        run "$OUT/build.log" cmake --preset "$PRESET"
        run "$OUT/build.log" cmake --build --preset "$PRESET" --target _StoreKit_SwiftUI
    fi
    make_tools
    run "$OUT/build.log" python3 "$ROOT/tools/build-harmony-theme.py" --arch "$ARCH"
    run "$OUT/build.log" build_folder CoreServices/SkyLightServer "$SAFE"
    run "$OUT/build.log" build_hidd
    run "$OUT/build.log" build_laptop_log
    run "$OUT/build.log" env EDEN_BUILD_DIR="$BUILD" EDEN_SDKROOT="$SDK" \
        bash tools/build-desktop-services.sh "$ARCH"
    if [ "$ARCH" = amd64 ]; then
        # Start clean: a renamed driver left behind would claim the same device twice.
        # System.kext comes from the kernel build above.
        _ext="$SYSROOT/System/Library/Extensions"
        find "$_ext" -mindepth 1 -maxdepth 1 ! -name System.kext -exec rm -rf {} +
        run "$OUT/build.log" build_folder Kernel/Extensions
        run "$OUT/build.log" sh tools/tests/HB-P1-HW-6-kext-symbols-gate.sh "$_ext" "$_ext/System.kext"
    fi
else
    [ -d "$SYSROOT" ] || die "nothing is built for $ARCH yet; run without --no-build"
    echo "[1/3] Compiling skipped (--no-build)"
fi

echo "[2/3] Packing the image (log: $OUT/image.log)"
: > "$OUT/image.log"
IMG="$OUT/edenos-$ARCH.img"
WORK="$BUILD/image-work/$ARCH" # xnu-boot.sh deletes its output folder first, so never pass $OUT.
mkdir -p "$WORK"
# Shipped images only: EDEN_SHIP_LESS=1 turns on the shared prune step (strip
# libraries, drop dev artifacts, drop local AI); gate/test images do not set it
# and keep their probes.  EDEN_SHIP_SYMBOLS_DIR keeps an unstripped copy of
# every stripped library for crash-report symbolication (CI artifact).
SYMBOLS="$OUT/symbols"
rm -rf "$SYMBOLS"
mkdir -p "$SYMBOLS"
if [ "$ARCH" = arm64 ]; then
    run "$OUT/image.log" env EDEN_SHIP_LESS=1 EDEN_SHIP_SYMBOLS_DIR="$SYMBOLS" \
        sh tools/qemu/eden-desktop.sh --arch arm64 --prepare-img --img-dir "$WORK"
    MADE=$(find "$WORK" -maxdepth 1 -name '*.img' -size +50M | head -1)
else
    run "$OUT/image.log" env EDEN_SHIP_LESS=1 EDEN_SHIP_SYMBOLS_DIR="$SYMBOLS" \
        sh tools/xnu-boot.sh --arch x86_64 --laptop --build-only --no-reuse-image --out "$WORK"
    MADE="$WORK/usb.img"
fi
[ -n "$MADE" ] && [ -f "$MADE" ] || die "no image was produced; see $OUT/image.log"
mv -f "$MADE" "$IMG"

echo "[3/3] Checking the image"
check_fresh() { # SYSROOT_REL_BIN SRC_DIR [EXTRA_HDR...]
    _bin="$SYSROOT/$1"; _src="$ROOT/$2"; shift 2
    [ -f "$_bin" ] || die "required binary /$1 missing from $SYSROOT"
    _newer=$(find "$_src" -type f \( -name '*.c' -o -name '*.m' -o -name '*.mm' -o -name '*.cpp' -o -name '*.h' \) -newer "$_bin" -print -quit 2>/dev/null || true)
    if [ -n "$_newer" ]; then
        die "stale binary /$1 is older than $_newer (rebuild before packing)"
    fi
    for _hdr in "$@"; do
        if [ -f "$ROOT/$_hdr" ] && [ "$ROOT/$_hdr" -nt "$_bin" ]; then
            die "stale binary /$1 is older than $_hdr (rebuild before packing)"
        fi
    done
}
if [ "$COMPILE" = 1 ]; then
    check_fresh "System/Library/CoreServices/SkyLightServer" "CoreServices/SkyLightServer"
    check_fresh "System/Library/PrivateFrameworks/SkyLight.framework/Versions/A/SkyLight" "Frameworks/SkyLight" "CoreServices/SkyLightServer/CARenderProto.h"
    check_fresh "System/Library/Frameworks/CoreGraphics.framework/Versions/A/CoreGraphics" "Frameworks/CoreGraphics" "CoreServices/SkyLightServer/CARenderProto.h"
    check_fresh "System/Library/Frameworks/AppKit.framework/Versions/C/AppKit" "Frameworks/AppKit" "CoreServices/SkyLightServer/CARenderProto.h"
    check_fresh "System/Applications/Pulse.app/Contents/MacOS/Pulse" "Applications/Pulse"
    check_fresh "System/Applications/Utilities/Terminal.app/Contents/MacOS/Terminal" "Applications/Terminal"
    check_fresh "System/Library/CoreServices/Atlas.app/Contents/MacOS/Atlas" "CoreServices/Filer"
fi
[ -x "$SYSROOT/System/Applications/Utilities/Terminal.app/Contents/MacOS/Terminal" ] || \
    die "required binary /System/Applications/Utilities/Terminal.app/Contents/MacOS/Terminal missing from $SYSROOT"
_lipo="$BUILD/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin/lipo"
[ -x "$_lipo" ] || _lipo=$(command -v lipo || command -v llvm-lipo || true)
for _req in usr/libexec/eden-auth usr/libexec/eden-wallpaper; do
    [ -x "$SYSROOT/$_req" ] || die "required helper /$_req missing from $SYSROOT"
    if [ -n "$_lipo" ]; then
        _archs=$("$_lipo" -archs "$SYSROOT/$_req" 2>/dev/null || true)
        case " $_archs " in
            *" $BSDARCH "*) ;;
            *) die "required helper /$_req has arch '$_archs', expected '$BSDARCH'" ;;
        esac
    fi
done
[ "$ARCH" = arm64 ] || run "$OUT/image.log" python3 -I tools/image/usbdisk.py verify "$IMG"
echo "Image:   $IMG"
echo "Size:    $(($(wc -c < "$IMG") / 1048576)) MB"
echo "SHA-256: $(shasum -a 256 "$IMG" | cut -d' ' -f1)"
echo "Source:  $(git rev-parse --short HEAD)$(git diff --quiet HEAD -- 2>/dev/null || echo ' with uncommitted changes')"
