#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
SELF=$(cd "$(dirname "$0")" && pwd)
WT=$(cd "$SELF/../../.." && pwd)
BASE=$(cd "$WT/../.." && pwd)
LANE=F167
BUILD=$BASE/build
SYSROOT=${SYSROOT:-$BUILD/sysroot-$LANE}
OBJ=$BUILD/out/arm64-obj-$LANE
OUT=${OUT:-$BASE/out/$LANE}
LOCK=$BASE/coord/buildlock
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
PROBES=$WT/tools/tests/F167-probe
JOBS=${JOBS:-4}
mkdir -p "$OUT" "$SYSROOT" "$OBJ" "$OBJ/logs" "$BASE/coord"
touch "$SYSROOT" "$OBJ" "$OUT"

[ -f "$SDK/usr/include/stdlib.h" ] || { echo "FAIL no SDK headers at $SDK"; exit 1; }
LANE_SDK=$OBJ/sdk/ravynOS-arm64.sdk
if [ ! -f "$LANE_SDK/usr/include/stdlib.h" ]; then
    mkdir -p "$OBJ/sdk"
    rm -rf "$LANE_SDK"
    cp -cR "$SDK" "$LANE_SDK" 2>/dev/null || cp -R "$SDK" "$LANE_SDK"
fi
SDK=$LANE_SDK

WRAP=$OBJ/tools
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain
mkdir -p "$WRAP"
printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec %s/usr/bin/clang --target=aarch64-apple-darwin -isysroot "%s" -D__RAVYNOS__ -include os/availability.h -I"%s/Frameworks/Security/header_symlinks" -I"%s/Frameworks/Security/header_symlinks/macOS" "$@"\n' "$TC" "$SDK" "$WT" "$WT" > "$WRAP/clang-arm64"
printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec %s/usr/bin/clang++ --target=aarch64-apple-darwin -isysroot "%s" -D__RAVYNOS__ -include os/availability.h -I"%s/Frameworks/Security/header_symlinks" -I"%s/Frameworks/Security/header_symlinks/macOS" "$@"\n' "$TC" "$SDK" "$WT" "$WT" > "$WRAP/clang++-arm64"
chmod +x "$WRAP/clang-arm64" "$WRAP/clang++-arm64"

lock() {
    deadline=$(( $(date +%s) + 1800 ))
    until mkdir "$LOCK" 2>/dev/null; do
        [ "$(date +%s)" -lt "$deadline" ] || { echo "LOCK TIMEOUT"; exit 1; }
        sleep 5
    done
    printf '%s %s build\n' "$LANE" "$$" > "$LOCK/owner"
    trap 'rm -rf "$LOCK" 2>/dev/null || true' EXIT
}

build_foundation() {
    lock
    BM_ARGS="TARGET_ARCH=arm64 ROOT_SOURCE_DIR=$WT SRCTOP=$WT SRCROOT=$WT ROOT_BINARY_DIR=$BUILD OBJTOP=$BUILD SYSROOT_DIR=$SYSROOT MAKEOBJDIRPREFIX=$OBJ RAVYN_SDKROOT=$SDK"
    VARS="ROOT_SOURCE_DIR ROOT_BINARY_DIR TARGET_ARCH ARCH_CONFIGS KERNEL_CONFIGS PROD_VERSION PROD_FAMILY DEVEL DARWIN_VERSION LLVM_VERSION_MAJOR LLVM_VERSION_MINOR LLVM_VERSION_PATCH LLVM_VERSION PROD_MAJOR PROD_MINOR PROD_PATCH DARWIN_MAJOR DARWIN_MINOR DARWIN_PATCH MACOS_VERSION_MIN MACOSX_DEPLOYMENT_TARGET RUNTIME_SPEC_PATH OPSYS MACHINE BuildArch CpuArch XNU_SOURCE_DIR KEXT_SOURCE_DIR SDK_SOURCE_DIR PLATFORM_SOURCE_DIR RAVYN_SDKROOT RAVYN_SDKROOT_MACOSX SYSROOT_DIR TARGET_TRIPLE MAKEOBJDIRPREFIX TOOLCHAIN TOOLS SRCTOP OBJTOP SRCROOT OBJROOT MK_AUTO_OBJ MK_UNIFIED_OBJDIR HOST_CC HOST_CXX HOST_LD"
    set --
    export SUBDIR=""
    for v in $VARS; do
        val=$(env -u SUBDIR bmake -C "$WT" $BM_ARGS -V "$v" 2>/dev/null || true)
        [ -n "$val" ] && set -- "$@" "$v=$val"
    done
    unset SUBDIR
    set -- "$@" TARGET_ARCH=arm64 SYSROOT_DIR="$SYSROOT" RAVYN_SDKROOT="$SDK" \
        MAKEOBJDIRPREFIX="$OBJ" HOST_CC=/usr/bin/clang HOST_CXX=/usr/bin/clang++ \
        ROOT_BINARY_DIR="$BUILD" OBJROOT="$BUILD" TOOLCHAIN="$TC" TOOLS="$TC/usr/bin" LD="$TC/usr/bin/ld64"
    cd "$WT"
    env CC="$WRAP/clang-arm64" CXX="$WRAP/clang++-arm64" MAKEOBJDIRPREFIX="$OBJ" \
        bmake -m "$WT/BSD/share/mk" -C Frameworks/Foundation -j"$JOBS" "$@" all
    FWK="$OBJ$WT/Frameworks/Foundation/Foundation.framework"
    if [ -d "$FWK" ]; then
        rm -rf "$SYSROOT/System/Library/Frameworks/Foundation.framework"
        mkdir -p "$SYSROOT/System/Library/Frameworks"
        cp -R "$FWK" "$SYSROOT/System/Library/Frameworks/"
        cp -f "$WT/Frameworks/Foundation/Info.plist" "$SYSROOT/System/Library/Frameworks/Foundation.framework/Versions/C/Resources/Info.plist"
        echo "STAGED $(shasum -a 256 "$SYSROOT/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation")"
    fi
    rm -rf "$LOCK" 2>/dev/null || true
    trap - EXIT
}

guest_probe() {
    name=${1:-F167-survey}
    src=${2:-$PROBES/$name.m}
    "$WRAP/clang-arm64" -O1 -fblocks -I"$WT/Frameworks/Foundation/Headers" -I"$WT/Frameworks" \
        -F"$SDK/System/Library/Frameworks" -o "$OUT/$name" "$src" \
        "$SYSROOT/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation" \
        -framework CoreFoundation -lSystem 2> "$OUT/$name.compile.log" || { cat "$OUT/$name.compile.log"; exit 1; }
    echo GUESTOK
}

host_probe() {
    name=${1:-F167-survey}
    src=${2:-$PROBES/$name.m}
    clang -O1 -fblocks -framework Foundation -o "$OUT/$name-host" "$src" 2> "$OUT/$name.hostcompile.log" || { cat "$OUT/$name.hostcompile.log"; exit 1; }
    /usr/bin/time -p timeout 60 "$OUT/$name-host" -AppleLocale en_US > "$OUT/$name.host1.txt" 2> "$OUT/$name.host1.time" || { echo HOSTRUN1FAIL; cat "$OUT/$name.host1.txt"; exit 1; }
    timeout 60 "$OUT/$name-host" -AppleLocale en_US > "$OUT/$name.host2.txt" 2>/dev/null || { echo HOSTRUN2FAIL; exit 1; }
    diff -u "$OUT/$name.host1.txt" "$OUT/$name.host2.txt" || { echo "HOST RUNS DIFFER"; exit 1; }
    if [ ! -f "$PROBES/$name.host.txt" ]; then
        cp "$OUT/$name.host1.txt" "$PROBES/$name.host.txt"
        echo "HOST GOLDEN CREATED"
        return
    fi
    diff -u "$PROBES/$name.host.txt" "$OUT/$name.host1.txt" || { echo "HOST GOLDEN MISMATCH"; exit 1; }
    echo HOSTOK
    printf 'host wall: '; grep real "$OUT/$name.host1.time" || true
}

local_probe() {
    name=${1:-F167-survey}
    timeout 180 env LANG=en_IN.UTF-8 DYLD_FRAMEWORK_PATH="$SYSROOT/System/Library/Frameworks" "$OUT/$name" -AppleLocale en_US > "$OUT/$name.local.txt" 2> "$OUT/$name.local.err" || true
    if diff -u "$PROBES/$name.host.txt" "$OUT/$name.local.txt" > "$OUT/$name.local.diff"; then
        echo LOCALOK
    else
        echo LOCALDIFF; head -n 160 "$OUT/$name.local.diff"
    fi
}

stage_foundation() {
    FWK="$OBJ$WT/Frameworks/Foundation/Foundation.framework"
    [ -d "$FWK" ] || { echo "FAIL no $FWK"; exit 1; }
    lock
    rm -rf "$SYSROOT/System/Library/Frameworks/Foundation.framework"
    mkdir -p "$SYSROOT/System/Library/Frameworks"
    cp -R "$FWK" "$SYSROOT/System/Library/Frameworks/"
    cp -f "$WT/Frameworks/Foundation/Info.plist" "$SYSROOT/System/Library/Frameworks/Foundation.framework/Versions/C/Resources/Info.plist"
    touch "$SYSROOT"
    echo "STAGED $(shasum -a 256 "$SYSROOT/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation")"
    rm -rf "$LOCK" 2>/dev/null || true
    trap - EXIT
}

stage() {
    lock
    mkdir -p "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share/f167"
    cp "$OUT/F167-survey" "$SYSROOT/usr/local/bin/"
    cp "$PROBES/F167-gate.sh" "$SYSROOT/usr/local/bin/F167-gate"
    cp "$PROBES/F167-survey.host.txt" "$SYSROOT/usr/local/share/f167/"
    chmod +x "$SYSROOT/usr/local/bin/F167-gate"
    echo STAGE-DONE
    rm -rf "$LOCK" 2>/dev/null || true
    trap - EXIT
}

case ${1:-all} in
    foundation) build_foundation ;;
    stage-fwk) stage_foundation ;;
    probe) shift; guest_probe "$@" ;;
    host) shift; host_probe "$@" ;;
    local) shift; local_probe "$@" ;;
    stage) stage ;;
    all)
        guest_probe
        host_probe
        local_probe
        stage
        ;;
esac
