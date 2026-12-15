#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Build Foundation in this worktree into the F129 sysroot, then probes.
set -eu
SELF=$(cd "$(dirname "$0")" && pwd)
WT=$(cd "$SELF/../../.." && pwd)
BASE=$(cd "$WT/../.." && pwd)
LANE=F129
BUILD=$BASE/build
SYSROOT=$BUILD/sysroot-$LANE
OBJ=$BUILD/out/arm64-obj-$LANE
OUT=${OUT:-$TMPDIR/opencode/$LANE}
LOCK=$BASE/coord/buildlock
SDK=$BUILD/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk
FALLBACK_SDK=$BASE/EdenOS/out/arm64-sdk
PROBES=$WT/tools/tests/F129-probe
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

build_framework() {
    name=$1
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
    build_one() {
        env CC="$WRAP/clang-arm64" CXX="$WRAP/clang++-arm64" MAKEOBJDIRPREFIX="$OBJ" \
            bmake -m "$WT/BSD/share/mk" -C Frameworks/$name -j"$JOBS" "$@"
    }
    build_one "$@" all
    if [ "$name" = CoreFoundation ]; then
        build_one "$@" CF_CLASS_REEXPORTS=yes cf-class-reexports
    fi
    FWK="$OBJ$WT/Frameworks/$name/$name.framework"
    if [ -d "$FWK" ]; then
        rm -rf "$SYSROOT/System/Library/Frameworks/$name.framework"
        mkdir -p "$SYSROOT/System/Library/Frameworks"
        cp -R "$FWK" "$SYSROOT/System/Library/Frameworks/"
        echo "STAGED $(shasum -a 256 "$SYSROOT/System/Library/Frameworks/$name.framework/Versions/"*/"$name")"
    fi
    rm -rf "$LOCK" 2>/dev/null || true
    trap - EXIT
}

guest_build_all() {
    "$WRAP/clang-arm64" -O1 -I"$WT/Frameworks/Foundation/Headers" -I"$WT/Frameworks" \
        -F"$SDK/System/Library/Frameworks" -o "$OUT/F129-probe" "$PROBES/F129-probe.m" \
        "$SYSROOT/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation" \
        -framework Security -framework CoreFoundation -lSystem 2> "$OUT/F129-probe.compile.log" || { cat "$OUT/F129-probe.compile.log"; exit 1; }
    "$WRAP/clang-arm64" -O1 -I"$WT/Frameworks/Foundation/Headers" -I"$WT/Frameworks" \
        -F"$SDK/System/Library/Frameworks" -o "$OUT/F125-probe" "$WT/tools/tests/F125-probe/F125-probe.m" \
        "$SYSROOT/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation" \
        -framework Security -framework CoreFoundation -lSystem 2> "$OUT/F125-probe.compile.log" || { cat "$OUT/F125-probe.compile.log"; exit 1; }
    "$WRAP/clang-arm64" -O1 -I"$WT/Frameworks/Foundation/Headers" -I"$WT/Frameworks" \
        -F"$SDK/System/Library/Frameworks" -o "$OUT/F121-probe" "$WT/tools/tests/F121-probe/F121-probe.m" \
        "$SYSROOT/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation" \
        -framework Security -framework CoreFoundation -lSystem 2> "$OUT/F121-probe.compile.log" || { cat "$OUT/F121-probe.compile.log"; exit 1; }
    "$WRAP/clang-arm64" -O1 -I"$WT/Frameworks/Foundation/Headers" -I"$WT/Frameworks" \
        -F"$SDK/System/Library/Frameworks" -o "$OUT/F118-probe" "$WT/tools/tests/F118-probe/F118-probe.m" \
        "$SYSROOT/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation" \
        -framework Security -framework CoreFoundation -lSystem 2> "$OUT/F118-probe.compile.log" || { cat "$OUT/F118-probe.compile.log"; exit 1; }
    "$WRAP/clang-arm64" -O1 -I"$WT/Frameworks/Foundation/Headers" -I"$WT/Frameworks" \
        -F"$SDK/System/Library/Frameworks" -o "$OUT/F98-probe" "$WT/tools/tests/F98-probe/F98-probe.m" \
        "$SYSROOT/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation" \
        -framework Security -framework CoreFoundation -lSystem 2> "$OUT/F98-probe.compile.log" || { cat "$OUT/F98-probe.compile.log"; exit 1; }
    "$WRAP/clang-arm64" -O1 -I"$WT/Frameworks/Foundation/Headers" -I"$WT/Frameworks" \
        -F"$SDK/System/Library/Frameworks" -o "$OUT/F98b-probe" "$WT/tools/tests/F98-probe/F98b-probe.m" \
        "$SYSROOT/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation" \
        -framework Security -framework CoreFoundation -lSystem 2> "$OUT/F98b-probe.compile.log" || { cat "$OUT/F98b-probe.compile.log"; exit 1; }
    "$WRAP/clang-arm64" -O1 -I"$WT/Frameworks/Foundation/Headers" -I"$WT/Frameworks" \
        -F"$SDK/System/Library/Frameworks" -o "$OUT/F113-probe" "$WT/tools/tests/F113-probe/F113-probe.m" \
        "$SYSROOT/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation" \
        -framework Security -framework CoreFoundation -lSystem 2> "$OUT/F113-probe.compile.log" || { cat "$OUT/F113-probe.compile.log"; exit 1; }
    "$WRAP/clang-arm64" -O1 -I"$WT/Frameworks/Foundation/Headers" -I"$WT/Frameworks" \
        -F"$SDK/System/Library/Frameworks" -o "$OUT/F94-probe" "$WT/tools/tests/F94-probe/F94-probe.m" \
        "$SYSROOT/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation" \
        -framework Security -framework CoreFoundation -lSystem 2> "$OUT/F94-probe.compile.log" || { cat "$OUT/F94-probe.compile.log"; exit 1; }
    "$WRAP/clang-arm64" -O1 -I"$WT/Frameworks/Foundation/Headers" -I"$WT/Frameworks" \
        -F"$SDK/System/Library/Frameworks" -o "$OUT/F93-probe" "$WT/tools/tests/F93-probe/F93-probe.m" \
        "$SYSROOT/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation" \
        -framework Security -framework CoreFoundation -lSystem 2> "$OUT/F93-probe.compile.log" || { cat "$OUT/F93-probe.compile.log"; exit 1; }
    "$WRAP/clang-arm64" -O1 -I"$WT/Frameworks/Foundation/Headers" -I"$WT/Frameworks" \
        -F"$SDK/System/Library/Frameworks" -o "$OUT/F73-machprobe" "$WT/tools/tests/F73-probe/F73-machprobe.m" \
        "$SYSROOT/System/Library/Frameworks/Foundation.framework/Versions/C/Foundation" \
        -framework Security -framework CoreFoundation -lSystem 2> "$OUT/F73-machprobe.compile.log" || { cat "$OUT/F73-machprobe.compile.log"; exit 1; }
    "$WRAP/clang-arm64" -O1 -w -F"$SDK/System/Library/Frameworks" -o "$OUT/F53-cf-classes" "$WT/tools/tests/F53-cf-classes.c" \
        -framework CoreFoundation -lobjc 2> "$OUT/F53-cf-classes.compile.log" || { cat "$OUT/F53-cf-classes.compile.log"; exit 1; }
    "$WRAP/clang-arm64" -O1 -w -F"$SDK/System/Library/Frameworks" -o "$OUT/F53-kcf" "$WT/tools/tests/F53-kcf.c" \
        -framework CoreFoundation -lobjc 2> "$OUT/F53-kcf.compile.log" || { cat "$OUT/F53-kcf.compile.log"; exit 1; }
    echo GUESTOK
}

host_check() {
    clang -O1 -framework Foundation -o "$OUT/F129-probe-host" "$PROBES/F129-probe.m" 2> "$OUT/F129.hostcompile.log" || { cat "$OUT/F129.hostcompile.log"; exit 1; }
    /usr/bin/time -p timeout 30 "$OUT/F129-probe-host" > "$OUT/F129.host1.txt" 2> "$OUT/F129.host1.time" || { echo HOSTRUN1FAIL; cat "$OUT/F129.host1.txt"; exit 1; }
    timeout 30 "$OUT/F129-probe-host" > "$OUT/F129.host2.txt" 2>&1 || { echo HOSTRUN2FAIL; exit 1; }
    diff -u "$OUT/F129.host1.txt" "$OUT/F129.host2.txt" || { echo "HOST RUNS DIFFER"; exit 1; }
    if [ ! -f "$PROBES/F129-probe.host.txt" ]; then
        cp "$OUT/F129.host1.txt" "$PROBES/F129-probe.host.txt"
        echo "HOST GOLDEN CREATED"
        return
    fi
    diff -u "$PROBES/F129-probe.host.txt" "$OUT/F129.host1.txt" || { echo "HOST GOLDEN MISMATCH"; exit 1; }
    echo HOSTOK
    printf 'host wall: '; grep real "$OUT/F129.host1.time" || true
}

local_check() {
    timeout 60 env LANG=en_IN.UTF-8 DYLD_FRAMEWORK_PATH="$SYSROOT/System/Library/Frameworks:$BUILD/sysroot-arm64/System/Library/Frameworks" "$OUT/F129-probe" > "$OUT/F129.local.txt" 2>&1 || true
    if diff -u "$PROBES/F129-probe.host.txt" "$OUT/F129.local.txt" > "$OUT/F129.local.diff"; then
        echo LOCALOK
    else
        echo LOCALDIFF; head -n 80 "$OUT/F129.local.diff"
    fi
}

local_regressions() {
    for p in F125-probe F121-probe F118-probe F113-probe F98-probe F98b-probe F94-probe F93-probe F73-machprobe; do
        case $p in
            F125-probe) golden=$WT/tools/tests/F125-probe/F125-probe.host.txt ;;
            F121-probe) golden=$WT/tools/tests/F121-probe/F121-probe.host.txt ;;
            F118-probe) golden=$WT/tools/tests/F118-probe/F118-probe.host.txt ;;
            F113-probe) golden=$WT/tools/tests/F113-probe/F113-probe.host.txt ;;
            F98-probe) golden=$WT/tools/tests/F98-probe/F98-probe.host.txt ;;
            F98b-probe) golden=$WT/tools/tests/F98-probe/F98b-probe.host.txt ;;
            F94-probe) golden=$WT/tools/tests/F94-probe/F94-probe.host.txt ;;
            F93-probe) golden=$WT/tools/tests/F93-probe/F93-probe.host.txt ;;
            F73-machprobe) golden=$WT/tools/tests/F73-probe/F73-machprobe.host.txt ;;
        esac
        timeout 60 env LANG=en_IN.UTF-8 DYLD_FRAMEWORK_PATH="$SYSROOT/System/Library/Frameworks:$BUILD/sysroot-arm64/System/Library/Frameworks" "$OUT/$p" > "$OUT/$p.local.txt" 2>&1 || true
        if [ "$p" = F73-machprobe ]; then
            grep -v "NSSocketPort_posix init" "$OUT/$p.local.txt" > "$OUT/$p.local.filtered" || true
            mv "$OUT/$p.local.filtered" "$OUT/$p.local.txt"
        fi
        if diff -q "$golden" "$OUT/$p.local.txt" > /dev/null 2>&1; then
            echo "$p LOCALOK"
        else
            echo "$p LOCALDIFF ($(diff "$golden" "$OUT/$p.local.txt" 2>/dev/null | wc -l) lines)"
        fi
    done
}

stage() {
    lock
    mkdir -p "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share/f129" "$SYSROOT/usr/local/share/f125" "$SYSROOT/usr/local/share/f121" "$SYSROOT/usr/local/share/f118" "$SYSROOT/usr/local/share/f113" "$SYSROOT/usr/local/share/f98" "$SYSROOT/usr/local/share/f93" "$SYSROOT/usr/local/share/f94" "$SYSROOT/usr/local/share/f73" "$SYSROOT/usr/local/share/F53"
    cp "$OUT/F129-probe" "$SYSROOT/usr/local/bin/"
    cp "$PROBES/F129-gate.sh" "$SYSROOT/usr/local/bin/F129-gate"
    cp "$PROBES/F129-probe.host.txt" "$SYSROOT/usr/local/share/f129/"
    chmod +x "$SYSROOT/usr/local/bin/F129-gate"
    cp "$OUT/F125-probe" "$SYSROOT/usr/local/bin/"
    cp "$WT/tools/tests/F125-probe/F125-gate.sh" "$SYSROOT/usr/local/bin/F125-gate"
    cp "$WT/tools/tests/F125-probe/F125-probe.host.txt" "$SYSROOT/usr/local/share/f125/"
    chmod +x "$SYSROOT/usr/local/bin/F125-gate"
    cp "$OUT/F121-probe" "$SYSROOT/usr/local/bin/"
    cp "$WT/tools/tests/F121-probe/F121-gate.sh" "$SYSROOT/usr/local/bin/F121-gate"
    cp "$WT/tools/tests/F121-probe/F121-probe.host.txt" "$SYSROOT/usr/local/share/f121/"
    chmod +x "$SYSROOT/usr/local/bin/F121-gate"
    cp "$OUT/F118-probe" "$SYSROOT/usr/local/bin/"
    cp "$WT/tools/tests/F118-probe/F118-gate.sh" "$SYSROOT/usr/local/bin/F118-gate"
    cp "$WT/tools/tests/F118-probe/F118-probe.host.txt" "$SYSROOT/usr/local/share/f118/"
    chmod +x "$SYSROOT/usr/local/bin/F118-gate"
    cp "$OUT/F113-probe" "$SYSROOT/usr/local/bin/"
    cp "$WT/tools/tests/F113-probe/F113-gate.sh" "$SYSROOT/usr/local/bin/F113-gate"
    cp "$WT/tools/tests/F113-probe/F113-probe.host.txt" "$SYSROOT/usr/local/share/f113/"
    chmod +x "$SYSROOT/usr/local/bin/F113-gate"
    cp "$OUT/F98-probe" "$OUT/F98b-probe" "$SYSROOT/usr/local/bin/"
    cp "$WT/tools/tests/F98-probe/F98-gate.sh" "$SYSROOT/usr/local/bin/F98-gate"
    cp "$WT/tools/tests/F98-probe/F98b-gate.sh" "$SYSROOT/usr/local/bin/F98b-gate"
    cp "$WT/tools/tests/F98-probe/F98-probe.host.txt" "$WT/tools/tests/F98-probe/F98b-probe.host.txt" "$SYSROOT/usr/local/share/f98/"
    chmod +x "$SYSROOT/usr/local/bin/F98-gate" "$SYSROOT/usr/local/bin/F98b-gate"
    cp "$OUT/F94-probe" "$SYSROOT/usr/local/bin/"
    cp "$WT/tools/tests/F94-probe/F94-gate.sh" "$SYSROOT/usr/local/bin/F94-gate"
    cp "$WT/tools/tests/F94-probe/F94-probe.host.txt" "$SYSROOT/usr/local/share/f94/"
    chmod +x "$SYSROOT/usr/local/bin/F94-gate"
    cp "$OUT/F93-probe" "$SYSROOT/usr/local/bin/"
    cp "$WT/tools/tests/F93-probe/F93-gate.sh" "$SYSROOT/usr/local/bin/F93-gate"
    cp "$WT/tools/tests/F93-probe/F93-probe.host.txt" "$SYSROOT/usr/local/share/f93/"
    chmod +x "$SYSROOT/usr/local/bin/F93-gate"
    cp "$OUT/F73-machprobe" "$SYSROOT/usr/local/bin/"
    cp "$WT/tools/tests/F73-probe/F73-mach-gate.sh" "$SYSROOT/usr/local/bin/F73-mach-gate"
    cp "$WT/tools/tests/F73-probe/F73-machprobe.host.txt" "$SYSROOT/usr/local/share/f73/"
    chmod +x "$SYSROOT/usr/local/bin/F73-mach-gate"
    cp "$OUT/F53-cf-classes" "$OUT/F53-kcf" "$SYSROOT/usr/local/bin/"
    cp "$WT/tools/tests/F53-gate.sh" "$SYSROOT/usr/local/bin/F53-gate"
    clang -O1 -w -o "$OUT/F53-cf-classes-host" "$WT/tools/tests/F53-cf-classes.c" -framework CoreFoundation -lobjc
    "$OUT/F53-cf-classes-host" "$WT/tools/tests/F53-classes.txt" > "$OUT/F53-cf-classes.host.txt"
    clang -O1 -w -o "$OUT/F53-kcf-host" "$WT/tools/tests/F53-kcf.c" -framework CoreFoundation
    "$OUT/F53-kcf-host" "$WT/tools/tests/F53-kcf.txt" > "$OUT/F53-kcf.host.txt"
    cp "$OUT/F53-cf-classes.host.txt" "$OUT/F53-kcf.host.txt" "$WT/tools/tests/F53-classes.txt" "$WT/tools/tests/F53-kcf.txt" "$SYSROOT/usr/local/share/F53/"
    chmod +x "$SYSROOT/usr/local/bin/F53-gate"
    echo STAGE-DONE
    rm -rf "$LOCK" 2>/dev/null || true
    trap - EXIT
}

case ${1:-all} in
    foundation) build_framework Foundation ;;
    corefoundation) build_framework CoreFoundation ;;
    probe) guest_build_all ;;
    host) host_check ;;
    local) local_check ;;
    locals) local_regressions ;;
    stage) stage ;;
    all)
        build_framework Foundation
        guest_build_all
        host_check
        local_check
        stage
        ;;
esac
