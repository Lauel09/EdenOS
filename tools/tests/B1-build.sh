#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
SYSROOT=$BUILD/sysroot-arm64
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
COORD=$ROOT/../coord
OUT=$ROOT/out/B1
LOG=$OUT/build.log
mkdir -p "$OUT"

[ -d "$SDK" ] || { echo "B1-build: SKIP no arm64 SDK at $SDK" >&2; exit 2; }
[ -x "$TC/usr/bin/clang++" ] || { echo "B1-build: SKIP toolchain missing" >&2; exit 2; }
[ -f "$SDK/usr/local/lib/kernel/libkmod.a" ] || {
    echo "B1-build: SKIP $SDK/usr/local/lib/kernel/libkmod.a missing" >&2; exit 2; }

LOCKED=0
lock_acquire() {
    _deadline=$(( $(date +%s) + 900 ))
    until mkdir "$COORD/buildlock" 2>/dev/null; do
        [ "$(date +%s)" -lt "$_deadline" ] || {
            echo "B1-build: FAIL buildlock busy >900s (owner: $(cat "$COORD/buildlock/owner" 2>/dev/null))" >&2
            exit 1
        }
        sleep 2
    done
    printf 'B1 %s B1-build\n' "$$" > "$COORD/buildlock/owner"
    LOCKED=1
}
lock_release() { [ "$LOCKED" = 1 ] && rm -rf "$COORD/buildlock"; LOCKED=0; }
trap 'lock_release' EXIT INT TERM

clean_products() {
    find "$1" \( -name '*.o' -o -name '.depend*' \) -type f -delete
    rm -f "$1/kmod_info.c"
    rm -rf "$1/$2.kext"
}

build_kext() {
    _name=$1
    _dir=$ROOT/Kernel/Extensions/$_name
    clean_products "$_dir" "$_name"
    echo "B1-build: bmake $_name (arm64)" | tee -a "$LOG"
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
      bmake -m "$ROOT/BSD/share/mk" -j2 -C "$_dir" all >>"$LOG" 2>&1 || {
        echo "B1-build: FAIL bmake $_name (log $LOG)" >&2
        clean_products "$_dir" "$_name"
        exit 1
    }
    _bin="$_dir/$_name.kext/Contents/MacOS/$_name"
    [ -f "$_bin" ] || { echo "B1-build: FAIL no binary for $_name" >&2; clean_products "$_dir" "$_name"; exit 1; }
    file "$_bin" | grep -q arm64 || { echo "B1-build: FAIL $_name not arm64: $(file "$_bin")" >&2; clean_products "$_dir" "$_name"; exit 1; }
    mkdir -p "$SYSROOT/System/Library/Extensions" "$SYSROOT/usr/local/share/B1"
    rm -rf "$SYSROOT/System/Library/Extensions/$_name.kext" "$SYSROOT/usr/local/share/B1/$_name.kext"
    cp -Rf "$_dir/$_name.kext" "$SYSROOT/System/Library/Extensions/"
    cp -Rf "$_dir/$_name.kext" "$SYSROOT/usr/local/share/B1/"
    echo "B1-build: staged $_name.kext $(file -b "$_bin")" | tee -a "$LOG"
    clean_products "$_dir" "$_name"
}

lock_acquire
: > "$LOG"
build_kext IONetworkingFamily
build_kext RavynVirtIONet

for _prog in B1-netprobe B1-regprobe; do
    "$TC/usr/bin/clang" -w -O1 --target=aarch64-apple-darwin19 -mmacos-version-min=10.15 --sysroot="$SDK" \
        -I"$ROOT/Frameworks" \
        -o "$OUT/$_prog" "$ROOT/tools/tests/$_prog.c" \
        -F"$SDK/System/Library/Frameworks" -framework IOKit -framework CoreFoundation \
        -L"$SDK/usr/lib" -lSystem >>"$LOG" 2>&1 || {
        echo "B1-build: FAIL $_prog cross build (log $LOG)" >&2
        exit 1
    }
    file "$OUT/$_prog" | grep -q arm64 || { echo "B1-build: FAIL $_prog not arm64" >&2; exit 1; }
    cp -f "$OUT/$_prog" "$SYSROOT/usr/local/bin/$_prog"
    chmod 755 "$SYSROOT/usr/local/bin/$_prog"
    echo "B1-build: staged $_prog $(file -b "$OUT/$_prog")" | tee -a "$LOG"
done

"$TC/usr/bin/clang" -w -O1 --target=aarch64-apple-darwin19 -mmacos-version-min=10.15 --sysroot="$SDK" \
    -I"$ROOT/Frameworks" -o "$OUT/ravyn-ifnamer" \
    "$ROOT/Kernel/Extensions/IONetworkingFamily/ifnamer/ravyn-ifnamer.c" \
    -F"$SDK/System/Library/Frameworks" -framework IOKit -framework CoreFoundation \
    -L"$SDK/usr/lib" -lSystem >>"$LOG" 2>&1 || {
    echo "B1-build: FAIL ravyn-ifnamer cross build (log $LOG)" >&2
    exit 1
}
file "$OUT/ravyn-ifnamer" | grep -q arm64 || { echo "B1-build: FAIL ravyn-ifnamer not arm64" >&2; exit 1; }
mkdir -p "$SYSROOT/usr/libexec" "$SYSROOT/System/Library/LaunchDaemons"
cp -f "$OUT/ravyn-ifnamer" "$SYSROOT/usr/libexec/ravyn-ifnamer"
chmod 755 "$SYSROOT/usr/libexec/ravyn-ifnamer"
cp -f "$ROOT/Kernel/Extensions/IONetworkingFamily/ifnamer/org.ravyn.ifnamer.plist" \
    "$SYSROOT/System/Library/LaunchDaemons/org.ravyn.ifnamer.plist"
echo "B1-build: staged ravyn-ifnamer $(file -b "$OUT/ravyn-ifnamer")" | tee -a "$LOG"

for sym in _start _stop RavynVirtIONet; do
    "$TC/usr/bin/nm" -g "$SYSROOT/System/Library/Extensions/RavynVirtIONet.kext/Contents/MacOS/RavynVirtIONet" 2>/dev/null | grep -q " $sym\$" ||
        echo "B1-build: WARN RavynVirtIONet symbol $sym not global" | tee -a "$LOG"
done
echo "B1-build: PASS"
