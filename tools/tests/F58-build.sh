#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# F58 lane build/staging driver. Usage: F58-build.sh build|reexports|probe-host|probe-load|eden
set -eu
EDEN=/Users/ariya/Documents/eden-os
WT=$EDEN/wt/F58
BUILD=$EDEN/build
SYSROOT=$BUILD/sysroot-F58
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
OBJ=$BUILD/out/arm64-obj-F58
WRAP=$BUILD/ninja-arm64/tools
LOCK=$EDEN/coord/buildlock
OUT=$EDEN/out/F58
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
PROBES="F58-cf-private F58-cf-urlconst"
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
    for p in $PROBES; do
        clang -O1 -w $HOST_INC -o "$OUT/$p-host" "$T/$p.c" -framework CoreFoundation
        timeout 30 "$OUT/$p-host" > "$OUT/$p.host1.txt"
        timeout 30 "$OUT/$p-host" > "$OUT/$p.host2.txt"
        cmp "$OUT/$p.host1.txt" "$OUT/$p.host2.txt"
        cp "$OUT/$p.host1.txt" "$T/$p.host.txt"
        echo "HOSTOK $p lines=$(wc -l < "$T/$p.host.txt")"
    done
    ;;
probe-load)
    for p in $PROBES; do
        "$TC/usr/bin/clang" --target=aarch64-apple-darwin --sysroot="$SDK" -O1 -w $HOST_INC \
            -o "$OUT/$p-guest" "$T/$p.c" -framework CoreFoundation
        DYLD_FRAMEWORK_PATH=$SYSROOT/System/Library/Frameworks timeout 30 "$OUT/$p-guest" > "$OUT/$p.load.txt"
        diff -u "$T/$p.host.txt" "$OUT/$p.load.txt"
        echo "LOADOK $p matches host golden against staged CoreFoundation"
    done
    ;;
probe56-load)
    for p in F56-cf-core F56-cf-data; do
        "$TC/usr/bin/clang" --target=aarch64-apple-darwin --sysroot="$SDK" -O1 -w $HOST_INC \
            -o "$OUT/$p-guest" "$EDEN/wt/F56/tools/tests/$p.c" -framework CoreFoundation
        DYLD_FRAMEWORK_PATH=$SYSROOT/System/Library/Frameworks timeout 30 "$OUT/$p-guest" > "$OUT/$p.load.txt"
        diff -u "$EDEN/wt/F56/tools/tests/$p.host.txt" "$OUT/$p.load.txt"
        echo "LOADOK $p matches F56 host golden against staged CoreFoundation"
    done
    ;;
eden)
    mkdir -p "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share/F58"
    for p in $PROBES; do
        "$TC/usr/bin/clang" --target=aarch64-apple-darwin --sysroot="$SDK" -O1 -w $HOST_INC \
            -o "$SYSROOT/usr/local/bin/$p" "$T/$p.c" -framework CoreFoundation
        cp -f "$T/$p.host.txt" "$SYSROOT/usr/local/share/F58/"
    done
    cp -f "$T/F58-gate.sh" "$SYSROOT/usr/local/bin/F58-gate"
    chmod +x "$SYSROOT/usr/local/bin/F58-gate" "$SYSROOT"/usr/local/bin/F58-cf-*
    echo "GUESTOK staged $SYSROOT"
    shasum -a 256 "$SYSROOT"/usr/local/bin/F58-cf-* "$SYSROOT/usr/local/bin/F58-gate" "$SYSROOT"/usr/local/share/F58/*
    ;;
*)
    echo "usage: $0 build|reexports|probe-host|probe-load|probe56-load|eden" >&2
    exit 2
    ;;
esac
