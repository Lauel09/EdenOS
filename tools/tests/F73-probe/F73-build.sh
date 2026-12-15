#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Build Foundation in this worktree into the F73 sysroot, then build the F73
# TLS probe. STAGE=yes copies the probe/gate/golden into the sysroot.
set -eu
SELF=$(cd "$(dirname "$0")" && pwd)
WT=$(cd "$SELF/../../.." && pwd)
BASE=$(cd "$WT/../.." && pwd)
LANE=F73
BUILD=$BASE/build
SYSROOT=$BUILD/sysroot-$LANE
OBJ=$BUILD/out/arm64-obj-$LANE
OUT=$BASE/out/$LANE
LOCK=$BASE/coord/buildlock
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
FALLBACK_SDK=$BASE/EdenOS/out/arm64-sdk
PROBES=$WT/tools/tests/F73-probe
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
TC=$OBJ/toolchain
mkdir -p "$WRAP" "$TC/usr/bin"
for t in clang clang++ nm strip lipo otool install; do
    [ -e "$TC/usr/bin/$t" ] || ln -sf "/usr/bin/$t" "$TC/usr/bin/$t"
done
[ -e "$TC/usr/bin/ar" ] || ln -sf /opt/homebrew/opt/llvm/bin/llvm-ar "$TC/usr/bin/ar"
[ -e "$TC/usr/bin/ranlib" ] || ln -sf /opt/homebrew/opt/llvm/bin/llvm-ranlib "$TC/usr/bin/ranlib"
[ -e "$TC/usr/bin/ld64" ] || ln -sf /usr/bin/ld "$TC/usr/bin/ld64"
printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec /usr/bin/clang --target=aarch64-apple-darwin -isysroot "%s" -D__RAVYNOS__ -include os/availability.h -I"%s/Frameworks/Security/header_symlinks" -I"%s/Frameworks/Security/header_symlinks/macOS" "$@"\n' "$SDK" "$WT" "$WT" > "$WRAP/clang-arm64"
printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec /usr/bin/clang++ --target=aarch64-apple-darwin -isysroot "%s" -D__RAVYNOS__ -include os/availability.h -I"%s/Frameworks/Security/header_symlinks" -I"%s/Frameworks/Security/header_symlinks/macOS" "$@"\n' "$SDK" "$WT" "$WT" > "$WRAP/clang++-arm64"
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

start_server() {
    python3 "$PROBES/F73-tls-server.py" "$PROBES/F73-server-cert.pem" "$PROBES/F73-server-key.pem" 27373 27374 > "$OUT/server.log" 2>&1 &
    SERVER_PID=$!
    deadline=$(( $(date +%s) + 10 ))
    while ! grep -q "F73 server ready" "$OUT/server.log" 2>/dev/null; do
        [ "$(date +%s)" -lt "$deadline" ] || { echo "SERVER TIMEOUT"; cat "$OUT/server.log"; exit 1; }
        sleep 0.2
    done
}

stop_server() {
    kill "$SERVER_PID" 2>/dev/null || true
    wait "$SERVER_PID" 2>/dev/null || true
}

host_check() {
    clang -O1 -framework Foundation -framework Security -o "$OUT/F73-tlsprobe-host" "$PROBES/F73-tlsprobe.m"
    start_server
    "$OUT/F73-tlsprobe-host" 127.0.0.1 27373 27374 "$PROBES/F73-server-cert.der" > "$OUT/F73-tlsprobe.host1.txt" 2>&1
    "$OUT/F73-tlsprobe-host" 127.0.0.1 27373 27374 "$PROBES/F73-server-cert.der" > "$OUT/F73-tlsprobe.host2.txt" 2>&1
    stop_server
    diff -u "$OUT/F73-tlsprobe.host1.txt" "$OUT/F73-tlsprobe.host2.txt" || { echo "HOST RUNS DIFFER"; exit 1; }
    diff -u "$PROBES/F73-tlsprobe.host.txt" "$OUT/F73-tlsprobe.host1.txt" || { echo "HOST GOLDEN MISMATCH"; exit 1; }
    echo HOSTOK
}

guest_build() {
    "$WRAP/clang-arm64" -O1 -I"$WT/Frameworks/Foundation/Headers" -I"$WT/Frameworks" \
        -F"$SDK/System/Library/Frameworks" -o "$OUT/F73-tlsprobe" "$PROBES/F73-tlsprobe.m" \
        "$SYSROOT/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation" \
        -framework Security -framework CoreFoundation -lSystem 2> "$OUT/F73-tlsprobe.compile.log"
    echo GUESTOK
}

local_check() {
    start_server
    timeout 60 env DYLD_FRAMEWORK_PATH="$SYSROOT/System/Library/Frameworks" "$OUT/F73-tlsprobe" 127.0.0.1 27373 27374 "$PROBES/F73-server-cert.der" > "$OUT/F73-tlsprobe.local.txt" 2>&1 || true
    stop_server
    if diff -u "$PROBES/F73-tlsprobe.host.txt" "$OUT/F73-tlsprobe.local.txt" > "$OUT/F73-tlsprobe.local.diff"; then
        echo LOCALOK
    else
        echo LOCAL DIFF; head -n 40 "$OUT/F73-tlsprobe.local.diff"
    fi
}

stage() {
    lock
    mkdir -p "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share/f73"
    cp "$OUT/F73-tlsprobe" "$SYSROOT/usr/local/bin/"
    cp "$PROBES/F73-gate.sh" "$SYSROOT/usr/local/bin/F73-gate"
    cp "$PROBES/F73-tlsprobe.host.txt" "$SYSROOT/usr/local/share/f73/"
    cp "$PROBES/F73-server-cert.pem" "$SYSROOT/usr/local/share/f73/"
    cp "$PROBES/F73-server-cert.der" "$SYSROOT/usr/local/share/f73/"
    chmod +x "$SYSROOT/usr/local/bin/F73-gate"
    rm -rf "$LOCK" 2>/dev/null || true
    trap - EXIT
    echo STAGE-DONE
}


mach_guest_build() {
    "$WRAP/clang-arm64" -O1 -I"$WT/Frameworks/Foundation/Headers" -I"$WT/Frameworks" \
        -F"$SDK/System/Library/Frameworks" -o "$OUT/F73-machprobe" "$PROBES/F73-machprobe.m" \
        "$SYSROOT/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation" \
        -framework Security -framework CoreFoundation -lSystem 2> "$OUT/F73-machprobe.compile.log"
    echo MACHGUESTOK
}

mach_host_check() {
    clang -O1 -framework Foundation -o "$OUT/F73-machprobe-host" "$PROBES/F73-machprobe.m" 2> "$OUT/F73-machprobe.hostcompile.log"
    timeout 30 "$OUT/F73-machprobe-host" > "$OUT/F73-machprobe.host1.txt" 2>&1
    timeout 30 "$OUT/F73-machprobe-host" > "$OUT/F73-machprobe.host2.txt" 2>&1
    diff -u "$OUT/F73-machprobe.host1.txt" "$OUT/F73-machprobe.host2.txt" || { echo "MACH HOST RUNS DIFFER"; exit 1; }
    if [ ! -f "$PROBES/F73-machprobe.host.txt" ]; then
        cp "$OUT/F73-machprobe.host1.txt" "$PROBES/F73-machprobe.host.txt"
        echo "MACH HOST GOLDEN CREATED"
        return
    fi
    diff -u "$PROBES/F73-machprobe.host.txt" "$OUT/F73-machprobe.host1.txt" || { echo "MACH HOST GOLDEN MISMATCH"; exit 1; }
    echo MACHHOSTOK
}

mach_local_check() {
    timeout 60 env DYLD_FRAMEWORK_PATH="$SYSROOT/System/Library/Frameworks" "$OUT/F73-machprobe" > "$OUT/F73-machprobe.local.txt" 2>&1 || true
    grep -v "NSSocketPort_posix init" "$OUT/F73-machprobe.local.txt" > "$OUT/F73-machprobe.local.filtered" || true
    if diff -u "$PROBES/F73-machprobe.host.txt" "$OUT/F73-machprobe.local.filtered" > "$OUT/F73-machprobe.local.diff"; then
        echo MACHLOCALOK
    else
        echo MACH LOCAL DIFF; head -n 60 "$OUT/F73-machprobe.local.diff"
    fi
}

mach_stage() {
    lock
    mkdir -p "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share/f73"
    cp "$OUT/F73-machprobe" "$SYSROOT/usr/local/bin/"
    cp "$PROBES/F73-mach-gate.sh" "$SYSROOT/usr/local/bin/F73-mach-gate"
    cp "$PROBES/F73-machprobe.host.txt" "$SYSROOT/usr/local/share/f73/"
    chmod +x "$SYSROOT/usr/local/bin/F73-mach-gate"
    rm -rf "$LOCK" 2>/dev/null || true
    trap - EXIT
    echo MACHSTAGE-DONE
}

case ${1:-all} in
foundation) build_foundation ;;
corefoundation) build_corefoundation ;;
probe) guest_build ;;
host) host_check ;;
local) local_check ;;
stage) stage ;;
machprobe) mach_guest_build ;;
machhost) mach_host_check ;;
machlocal) mach_local_check ;;
machstage) mach_stage ;;
all)
    build_foundation
    guest_build
    host_check
    local_check
    ;;
esac
