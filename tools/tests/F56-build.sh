#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# F56 lane build/staging driver: CoreFoundation in the F56 worktree and sysroot.
# Usage: F56-build.sh build|reexports|probe-host|probe-load|data-host|data-load|eden
set -eu
EDEN=/Users/ariya/Documents/eden-os
WT=$EDEN/wt/F56
BUILD=$EDEN/build
SYSROOT=$BUILD/sysroot-F56
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
OBJ=$BUILD/out/arm64-obj-F56
WRAP=$BUILD/ninja-arm64/tools
LOCK=$EDEN/coord/buildlock
OUT=$EDEN/out/F56
T=$WT/tools/tests
PRIV=$SDK/System/Library/Frameworks/CoreFoundation.framework/PrivateHeaders
INC=$OUT/inc
MODE=${1:-all}
mkdir -p "$OUT" "$INC"
ln -sfn "$PRIV" "$INC/CoreFoundation"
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
HOST_INC="-I$INC -I$PRIV"
case $MODE in
build)
    lock
    mkdir -p "$OBJ"
    env $BMK_ENV /opt/homebrew/bin/bmake -C "$WT" -j4 $BMK_VARS TOP_SUBDIR=Frameworks FMWK_SUBDIR=CoreFoundation Frameworks
    ;;
reexports)
    lock
    env $BMK_ENV /opt/homebrew/bin/bmake -C "$WT/Frameworks/CoreFoundation" -j2 $BMK_VARS CF_CLASS_REEXPORTS=yes cf-class-reexports
    ;;
probe-host)
    clang -O1 -w $HOST_INC -o "$OUT/F56-cf-core-host" "$T/F56-cf-core.c" -framework CoreFoundation
    timeout 30 "$OUT/F56-cf-core-host" > "$OUT/probe.host1.txt"
    timeout 30 "$OUT/F56-cf-core-host" > "$OUT/probe.host2.txt"
    cmp "$OUT/probe.host1.txt" "$OUT/probe.host2.txt"
    cp "$OUT/probe.host1.txt" "$T/F56-cf-core.host.txt"
    echo "HOSTOK lines=$(wc -l < "$T/F56-cf-core.host.txt")"
    ;;
probe-load)
    "$TC/usr/bin/clang" --target=aarch64-apple-darwin --sysroot="$SDK" -O1 -w $HOST_INC \
        -o "$OUT/F56-cf-core-guest" "$T/F56-cf-core.c" -framework CoreFoundation
    DYLD_FRAMEWORK_PATH=$SYSROOT/System/Library/Frameworks timeout 30 "$OUT/F56-cf-core-guest" > "$OUT/probe.load.txt"
    diff -u "$T/F56-cf-core.host.txt" "$OUT/probe.load.txt"
    echo "LOADOK F56 probe matches host golden against staged CoreFoundation"
    ;;
data-host)
    clang -O1 -w $HOST_INC -o "$OUT/F56-cf-data-host" "$T/F56-cf-data.c" -framework CoreFoundation
    timeout 30 "$OUT/F56-cf-data-host" > "$OUT/data.host1.txt"
    timeout 30 "$OUT/F56-cf-data-host" > "$OUT/data.host2.txt"
    cmp "$OUT/data.host1.txt" "$OUT/data.host2.txt"
    cp "$OUT/data.host1.txt" "$T/F56-cf-data.host.txt"
    echo "HOSTOK lines=$(wc -l < "$T/F56-cf-data.host.txt")"
    ;;
data-load)
    "$TC/usr/bin/clang" --target=aarch64-apple-darwin --sysroot="$SDK" -O1 -w $HOST_INC \
        -o "$OUT/F56-cf-data-guest" "$T/F56-cf-data.c" -framework CoreFoundation
    DYLD_FRAMEWORK_PATH=$SYSROOT/System/Library/Frameworks timeout 30 "$OUT/F56-cf-data-guest" > "$OUT/data.load.txt"
    diff -u "$T/F56-cf-data.host.txt" "$OUT/data.load.txt"
    echo "LOADOK F56 data probe matches host golden against staged CoreFoundation"
    ;;
eden)
    mkdir -p "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share/F56"
    "$TC/usr/bin/clang" --target=aarch64-apple-darwin --sysroot="$SDK" -O1 -w $HOST_INC \
        -o "$SYSROOT/usr/local/bin/F56-cf-core" "$T/F56-cf-core.c" -framework CoreFoundation
    "$TC/usr/bin/clang" --target=aarch64-apple-darwin --sysroot="$SDK" -O1 -w $HOST_INC \
        -o "$SYSROOT/usr/local/bin/F56-cf-data" "$T/F56-cf-data.c" -framework CoreFoundation
    cp -f "$T/F56-gate.sh" "$SYSROOT/usr/local/bin/F56-gate"
    cp -f "$T/F56-cf-core.host.txt" "$T/F56-cf-data.host.txt" "$SYSROOT/usr/local/share/F56/"
    chmod +x "$SYSROOT/usr/local/bin/F56-gate" "$SYSROOT/usr/local/bin/F56-cf-core" "$SYSROOT/usr/local/bin/F56-cf-data"
    echo "GUESTOK staged $SYSROOT"
    shasum -a 256 "$SYSROOT/usr/local/bin/F56-cf-core" "$SYSROOT/usr/local/bin/F56-cf-data" "$SYSROOT/usr/local/bin/F56-gate" \
        "$SYSROOT/usr/local/share/F56/F56-cf-core.host.txt" "$SYSROOT/usr/local/share/F56/F56-cf-data.host.txt"
    ;;
*)
    echo "usage: $0 build|reexports|probe-host|probe-load|data-host|data-load|eden" >&2
    exit 2
    ;;
esac
