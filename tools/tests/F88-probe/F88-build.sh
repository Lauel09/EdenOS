#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Build Foundation in this worktree into the F73 sysroot, then build the F73
# TLS probe. STAGE=yes copies the probe/gate/golden into the sysroot.
set -eu
SELF=$(cd "$(dirname "$0")" && pwd)
WT=$(cd "$SELF/../../.." && pwd)
BASE=$(cd "$WT/../.." && pwd)
LANE=F88
BUILD=$BASE/build
SYSROOT=$BUILD/sysroot-$LANE
OBJ=$BUILD/out/arm64-obj-$LANE
OUT=$BASE/out/$LANE
LOCK=$BASE/coord/buildlock
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
FALLBACK_SDK=$BASE/EdenOS/out/arm64-sdk
PROBES=$WT/tools/tests/F88-probe
JOBS=${JOBS:-2}
STAGE=${STAGE:-no}
mkdir -p "$OUT" "$SYSROOT" "$OBJ" "$OBJ/logs"

if [ ! -f "$SDK/usr/include/stdlib.h" ]; then
    SDK=$FALLBACK_SDK
    echo "using fallback SDK $SDK"
fi
[ -f "$SDK/usr/include/stdlib.h" ] || { echo "FAIL no SDK headers"; exit 1; }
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
        echo "STAGED $(shasum -a 256 "$SYSROOT/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation")"
    fi
    rm -rf "$LOCK" 2>/dev/null || true
    trap - EXIT
}



build_corefoundation() {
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
    set -- "$@" CF_CLASS_REEXPORTS=yes TARGET_ARCH=arm64 SYSROOT_DIR="$SYSROOT" RAVYN_SDKROOT="$SDK" \
        MAKEOBJDIRPREFIX="$OBJ" HOST_CC=/usr/bin/clang HOST_CXX=/usr/bin/clang++ \
        ROOT_BINARY_DIR="$BUILD" OBJROOT="$BUILD" TOOLCHAIN="$TC" TOOLS="$TC/usr/bin" LD="$TC/usr/bin/ld64"
    cd "$WT"
    env CC="$WRAP/clang-arm64" CXX="$WRAP/clang++-arm64" MAKEOBJDIRPREFIX="$OBJ" \
        bmake -m "$WT/BSD/share/mk" -C Frameworks/CoreFoundation -j"$JOBS" "$@" all cf-class-reexports
    CFBIN="$SYSROOT/System/Library/Frameworks/CoreFoundation.framework/Versions/A/CoreFoundation"
    if [ -f "$CFBIN" ]; then
        echo "CFSTAGED $(shasum -a 256 "$CFBIN")"
    fi
    rm -rf "$LOCK" 2>/dev/null || true
    trap - EXIT
}


guest_build_all() {
    "$WRAP/clang-arm64" -O1 -I"$WT/Frameworks/Foundation/Headers" -I"$WT/Frameworks" \
        -F"$SDK/System/Library/Frameworks" -o "$OUT/F88-machprobe" "$PROBES/F88-machprobe.m" \
        "$SYSROOT/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation" \
        -framework Security -framework CoreFoundation -lSystem 2> "$OUT/F88-machprobe.compile.log" || { cat "$OUT/F88-machprobe.compile.log"; exit 1; }
    "$WRAP/clang-arm64" -O1 -I"$WT/Frameworks/Foundation/Headers" -I"$WT/Frameworks" \
        -F"$SDK/System/Library/Frameworks" -o "$OUT/F88-surface" "$PROBES/surface.m" \
        "$SYSROOT/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation" \
        -framework Security -framework CoreFoundation -lSystem 2> "$OUT/F88-surface.compile.log" || { cat "$OUT/F88-surface.compile.log"; exit 1; }
    echo GUESTOK
}

host_check() {
    clang -O1 -framework Foundation -o "$OUT/F88-machprobe-host" "$PROBES/F88-machprobe.m" 2> "$OUT/F88.hostcompile.log" || { cat "$OUT/F88.hostcompile.log"; exit 1; }
    /usr/bin/time -p timeout 30 "$OUT/F88-machprobe-host" > "$OUT/F88.host1.txt" 2> "$OUT/F88.host1.time" || { echo HOSTRUN1FAIL; cat "$OUT/F88.host1.txt"; exit 1; }
    timeout 30 "$OUT/F88-machprobe-host" > "$OUT/F88.host2.txt" 2>&1 || { echo HOSTRUN2FAIL; exit 1; }
    diff -u "$OUT/F88.host1.txt" "$OUT/F88.host2.txt" || { echo "HOST RUNS DIFFER"; exit 1; }
    if [ ! -f "$PROBES/F88-machprobe.host.txt" ]; then
        cp "$OUT/F88.host1.txt" "$PROBES/F88-machprobe.host.txt"
        echo "HOST GOLDEN CREATED"
        return
    fi
    diff -u "$PROBES/F88-machprobe.host.txt" "$OUT/F88.host1.txt" || { echo "HOST GOLDEN MISMATCH"; exit 1; }
    echo HOSTOK
    printf 'host wall: '; grep real "$OUT/F88.host1.time" || true
}

local_check() {
    timeout 60 env DYLD_FRAMEWORK_PATH="$SYSROOT/System/Library/Frameworks" "$OUT/F88-machprobe" > "$OUT/F88.local.txt" 2>&1 || true
    if diff -u "$PROBES/F88-machprobe.host.txt" "$OUT/F88.local.txt" > "$OUT/F88.local.diff"; then
        echo LOCALOK
    else
        echo LOCALDIFF; head -n 80 "$OUT/F88.local.diff"
    fi
}

stage() {
    lock
    mkdir -p "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share/f88"
    cp "$OUT/F88-machprobe" "$SYSROOT/usr/local/bin/"
    cp "$PROBES/F88-mach-gate.sh" "$SYSROOT/usr/local/bin/F88-mach-gate"
    cp "$PROBES/F88-machprobe.host.txt" "$SYSROOT/usr/local/share/f88/"
    chmod +x "$SYSROOT/usr/local/bin/F88-mach-gate"
    rm -rf "$LOCK" 2>/dev/null || true
    trap - EXIT
    echo STAGE-DONE
}

surface_local() {
    timeout 60 env DYLD_FRAMEWORK_PATH="$SYSROOT/System/Library/Frameworks" "$OUT/F88-surface" > "$OUT/F88-surface.local.txt" 2>&1 || true
    echo SURFACELOCAL lines=$(wc -l < "$OUT/F88-surface.local.txt")
}

case ${1:-all} in
foundation) build_foundation ;;
corefoundation) build_corefoundation ;;
probe) guest_build_all ;;
host) host_check ;;
local) local_check ;;
stage) stage ;;
surfacelocal) surface_local ;;
all)
    build_foundation
    guest_build_all
    host_check
    local_check
    stage
    ;;
esac
