#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
SELF=$(cd "$(dirname "$0")" && pwd)
WT=$(cd "$SELF/../.." && pwd)
EDEN=$(cd "$WT/../.." && pwd)
BUILD=$EDEN/build
SYSROOT=$BUILD/sysroot-F68
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
OBJ=$BUILD/out/arm64-obj-F68
WRAP=$BUILD/ninja-arm64/tools
LOCK=$EDEN/coord/buildlock
OUT=$EDEN/out/F68
MODE=${1:-build}
mkdir -p "$OUT" "$OBJ"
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
    env $BMK_ENV /opt/homebrew/bin/bmake -C "$WT/Frameworks/CoreData" -j4 $BMK_VARS CoreData
    ;;
probe)
    lock
    mkdir -p "$SYSROOT/usr/local/bin"
    $WRAP/cc -fobjc-exceptions -g --sysroot="$SDK" -I"$WT/Frameworks" \
        -o "$SYSROOT/usr/local/bin/F68-coredata" "$WT/tools/tests/F68-coredata.m" \
        -F"$SYSROOT/System/Library/Frameworks" -framework CoreData -framework Foundation \
        -framework CoreFoundation -lSystem
    echo "staged $SYSROOT/usr/local/bin/F68-coredata"
    ;;
probe59)
    lock
    mkdir -p "$SYSROOT/usr/local/bin"
    $WRAP/cc -fobjc-exceptions -g --sysroot="$SDK" -I"$WT/Frameworks" \
        -o "$SYSROOT/usr/local/bin/F59-coredata" "$WT/tools/tests/F59-coredata.m" \
        -F"$SYSROOT/System/Library/Frameworks" -framework CoreData -framework Foundation \
        -framework CoreFoundation -lSystem
    echo "staged $SYSROOT/usr/local/bin/F59-coredata"
    ;;
stage)
    lock
    F=$OBJ$WT/Frameworks/CoreData/CoreData.framework
    [ -d "$F" ] || F=$(find "$OBJ" -maxdepth 8 -name CoreData.framework -type d | head -1)
    [ -d "$F" ] || { echo "no built framework in $OBJ"; exit 1; }
    D=$SYSROOT/System/Library/Frameworks/CoreData.framework
    rm -rf "$D"
    cp -R "$F" "$D"
    echo "staged $D"
    ;;
esac
