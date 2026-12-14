#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# F53 lane build/staging driver: CoreFoundation in the F53 worktree and sysroot.
# Usage: F53-build.sh build|reexports|host|load|eden
set -eu
EDEN=/Users/ariya/Documents/eden-os
WT=$EDEN/wt/F53
BUILD=$EDEN/build
SYSROOT=$BUILD/sysroot-F53
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
OBJ=$BUILD/out/arm64-obj-F53
WRAP=$BUILD/ninja-arm64/tools
LOCK=$EDEN/coord/buildlock
OUT=$EDEN/out/F53
T=$WT/tools/tests
MODE=${1:-all}
mkdir -p "$OUT"
lock() {
    deadline=$(( $(date +%s) + 3600 ))
    until mkdir "$LOCK" 2>/dev/null; do
        [ "$(date +%s)" -lt "$deadline" ] || { echo "LOCK TIMEOUT"; exit 1; }
        sleep 5
    done
    trap 'rmdir "$LOCK" 2>/dev/null || true' EXIT
}
BMK_VARS="TARGET_ARCH=arm64 CpuArch=aarch64 ROOT_SOURCE_DIR=$WT ROOT_BINARY_DIR=$BUILD SYSROOT_DIR=$SYSROOT RAVYN_SDKROOT=$SDK MAKEOBJDIRPREFIX=$OBJ AR=$TC/usr/bin/ar RANLIB=$TC/usr/bin/ranlib NM=$TC/usr/bin/nm LD=$TC/usr/bin/ld64 HOST_CC=/usr/bin/clang HOST_CXX=/usr/bin/clang++ LLVM_VERSION_MAJOR=17 LLVM_VERSION_MINOR=0 LLVM_VERSION_PATCH=6 LLVM_VERSION=17.0.6 SKIP_STAGE_DEPS=1"
BMK_ENV="MAKESYSPATH=$WT/BSD/share/mk MAKEOBJDIRPREFIX=$OBJ CC=$WRAP/cc CXX=$WRAP/cxx TARGET_CLANG=$WRAP/cc"
case $MODE in
build)
    lock
    mkdir -p "$OBJ"
    env $BMK_ENV /opt/homebrew/bin/bmake -C "$WT" -j2 $BMK_VARS TOP_SUBDIR=Frameworks FMWK_SUBDIR=CoreFoundation Frameworks
    ;;
reexports)
    lock
    env $BMK_ENV /opt/homebrew/bin/bmake -C "$WT/Frameworks/CoreFoundation" -j2 $BMK_VARS CF_CLASS_REEXPORTS=yes cf-class-reexports
    ;;
host)
    clang -O1 -w -o "$OUT/F53-cf-classes-host" "$T/F53-cf-classes.c" -framework CoreFoundation -lobjc
    "$OUT/F53-cf-classes-host" "$T/F53-classes.txt" > "$OUT/run1.txt"
    "$OUT/F53-cf-classes-host" "$T/F53-classes.txt" > "$OUT/run2.txt"
    cmp "$OUT/run1.txt" "$OUT/run2.txt"
    cp "$OUT/run1.txt" "$T/F53-cf-classes.host.txt"
    clang -O1 -w -o "$OUT/F53-kcf-host" "$T/F53-kcf.c" -framework CoreFoundation
    "$OUT/F53-kcf-host" "$T/F53-kcf.txt" > "$OUT/run1.txt"
    "$OUT/F53-kcf-host" "$T/F53-kcf.txt" > "$OUT/run2.txt"
    cmp "$OUT/run1.txt" "$OUT/run2.txt"
    cp "$OUT/run1.txt" "$T/F53-kcf.host.txt"
    echo "HOSTOK classes=$(wc -l < "$T/F53-cf-classes.host.txt") kcf=$(wc -l < "$T/F53-kcf.host.txt")"
    ;;
load)
    DYLD_FRAMEWORK_PATH=$SYSROOT/System/Library/Frameworks "$SYSROOT/usr/local/bin/F53-cf-classes" "$SYSROOT/usr/local/share/F53/F53-classes.txt" > "$OUT/load1.txt"
    diff -u "$T/F53-cf-classes.host.txt" "$OUT/load1.txt"
    DYLD_FRAMEWORK_PATH=$SYSROOT/System/Library/Frameworks "$SYSROOT/usr/local/bin/F53-kcf" "$SYSROOT/usr/local/share/F53/F53-kcf.txt" > "$OUT/load2.txt"
    diff -u "$T/F53-kcf.host.txt" "$OUT/load2.txt"
    echo "LOADOK staged CoreFoundation matches host goldens"
    ;;
eden)
    mkdir -p "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share/F53"
    "$TC/usr/bin/clang" --target=aarch64-apple-darwin --sysroot="$SDK" -O1 -w \
        -o "$SYSROOT/usr/local/bin/F53-cf-classes" "$T/F53-cf-classes.c" -framework CoreFoundation -lobjc
    "$TC/usr/bin/clang" --target=aarch64-apple-darwin --sysroot="$SDK" -O1 -w \
        -o "$SYSROOT/usr/local/bin/F53-kcf" "$T/F53-kcf.c" -framework CoreFoundation
    cp -f "$T/F53-gate.sh" "$SYSROOT/usr/local/bin/F53-gate"
    cp -f "$T/F53-cf-classes.host.txt" "$T/F53-kcf.host.txt" "$SYSROOT/usr/local/share/F53/"
    cp -f "$T/F53-classes.txt" "$T/F53-kcf.txt" "$SYSROOT/usr/local/share/F53/"
    chmod +x "$SYSROOT/usr/local/bin/F53-gate" "$SYSROOT/usr/local/bin/F53-cf-classes" "$SYSROOT/usr/local/bin/F53-kcf"
    echo "GUESTOK staged $SYSROOT"
    shasum -a 256 "$SYSROOT/usr/local/bin/F53-cf-classes" "$SYSROOT/usr/local/bin/F53-kcf" \
        "$SYSROOT/usr/local/bin/F53-gate" "$SYSROOT/usr/local/share/F53/F53-cf-classes.host.txt" \
        "$SYSROOT/usr/local/share/F53/F53-kcf.host.txt" "$SYSROOT/usr/local/share/F53/F53-classes.txt" \
        "$SYSROOT/usr/local/share/F53/F53-kcf.txt"
    ;;
*)
    echo "usage: $0 build|reexports|host|load|eden" >&2
    exit 2
    ;;
esac
