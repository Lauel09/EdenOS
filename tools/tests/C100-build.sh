#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BASE=
for cand in "$ROOT/../../build" "$ROOT/../build"; do
    if [ -d "$cand/Developer/Platforms/ravynOS.platform/Developer/SDKs" ]; then
        BASE=$(CDPATH= cd -- "$cand" && pwd -P)
        break
    fi
done
[ -n "$BASE" ] || { echo "C100-build: SKIP no build tree" >&2; exit 2; }
SYSROOT=$BASE/sysroot-C100
COORD=$BASE/../coord
OUT=$ROOT/../../out/C100
mkdir -p "$OUT/host" "$OUT/guest"
cd "$ROOT" || exit 1
LANE=C100

host_bin=$OUT/host/C100-probe
host_flat=$OUT/host/C100-probe-flat
guest_bin=$OUT/guest/C100-probe
check_bin=$OUT/host/C100-check

build_probes() {
    xcrun clang -O1 -w -fno-builtin -o "$host_bin" tools/tests/C100-probe.c
    xcrun clang -O1 -w -fno-builtin -Wl,-flat_namespace -o "$host_flat" tools/tests/C100-probe.c
    xcrun clang -O1 -w -o "$check_bin" tools/tests/C100-check.c
    xcrun clang -O1 -w -fno-builtin -arch arm64 -mmacosx-version-min=26.0 \
        -o "$guest_bin" tools/tests/C100-probe.c
}

case "${1:-}" in
--golden)
    build_probes
    "$host_bin" > "$OUT/g1.txt" 2>/dev/null
    "$host_bin" > "$OUT/g2.txt" 2>/dev/null
    diff -u "$OUT/g1.txt" "$OUT/g2.txt" >/dev/null || {
        echo "C100-build: FAIL host output not deterministic" >&2
        diff -u "$OUT/g1.txt" "$OUT/g2.txt" | head -20 >&2
        exit 1
    }
    cp -f "$OUT/g1.txt" tools/tests/C100-probe.host.txt
    shasum -a 256 tools/tests/C100-probe.host.txt
    ;;
--check-host)
    build_probes
    "$host_bin" > "$OUT/h1.txt" 2>/dev/null
    DYLD_INSERT_LIBRARIES="$SYSROOT/usr/lib/system/libsystem_m.dylib" "$host_flat" > "$OUT/h2.txt" 2>/dev/null
    "$check_bin" "$OUT/h1.txt" "$OUT/h2.txt" tools/tests/C100-probe.variants.txt
    ;;
--stage)
    _deadline=$(( $(date +%s) + 900 ))
    until mkdir "$COORD/buildlock" 2>/dev/null; do
        [ "$(date +%s)" -lt "$_deadline" ] || { echo "C100-build: FAIL buildlock busy >900s" >&2; exit 1; }
        sleep 2
    done
    trap 'rm -rf "$COORD/buildlock"' EXIT INT TERM
    printf 'C100 %s C100-build\n' "$$" > "$COORD/buildlock/owner"
    build_probes
    mkdir -p "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share/C100"
    cp -f "$guest_bin" "$SYSROOT/usr/local/bin/C100-probe"
    cp -f tools/tests/C100-probe.host.txt "$SYSROOT/usr/local/share/C100/C100-probe.host.txt"
    cp -f tools/tests/C100-probe.variants.txt "$SYSROOT/usr/local/share/C100/C100-probe.variants.txt"
    cp -f "$check_bin" "$SYSROOT/usr/local/bin/C100-check"
    shasum -a 256 "$SYSROOT/usr/local/bin/C100-probe" \
        "$SYSROOT/usr/local/bin/C100-check" \
        "$SYSROOT/usr/local/share/C100/C100-probe.host.txt" \
        "$SYSROOT/usr/local/share/C100/C100-probe.variants.txt"
    ;;
--libs)
    export TARGET_ARCH=arm64
    export MAKEOBJDIRPREFIX="$BASE/out/arm64-obj-C100"
    export SYSROOT_DIR="$SYSROOT"
    export RAVYN_SDKROOT="$BASE/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
    export MAKESYSPATH="$ROOT/BSD/share/mk"
    mkdir -p "$MAKEOBJDIRPREFIX/tools"
    TC="$BASE/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain"
    printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s/usr/bin/clang" --target=aarch64-apple-darwin "$@"\n' "$TC" > "$MAKEOBJDIRPREFIX/tools/clang-arm64"
    chmod +x "$MAKEOBJDIRPREFIX/tools/clang-arm64"
    export CC="$MAKEOBJDIRPREFIX/tools/clang-arm64"
    VARS="ROOT_SOURCE_DIR ROOT_BINARY_DIR TARGET_ARCH ARCH_CONFIGS KERNEL_CONFIGS PROD_VERSION PROD_FAMILY DEVEL DARWIN_VERSION LLVM_VERSION_MAJOR LLVM_VERSION_MINOR LLVM_VERSION_PATCH LLVM_VERSION PROD_MAJOR PROD_MINOR PROD_PATCH DARWIN_MAJOR DARWIN_MINOR DARWIN_PATCH MACOS_VERSION_MIN MACOSX_DEPLOYMENT_TARGET RUNTIME_SPEC_PATH OPSYS MACHINE BuildArch CpuArch XNU_SOURCE_DIR KEXT_SOURCE_DIR SDK_SOURCE_DIR PLATFORM_SOURCE_DIR RAVYN_SDKROOT RAVYN_SDKROOT_MACOSX SYSROOT_DIR TARGET_TRIPLE MAKEOBJDIRPREFIX TOOLCHAIN TOOLS SRCTOP OBJTOP SRCROOT OBJROOT MK_AUTO_OBJ MK_UNIFIED_OBJDIR HOST_CC HOST_CXX HOST_LD"
    BM_ARGS="TARGET_ARCH=arm64 ROOT_SOURCE_DIR=$ROOT SRCTOP=$ROOT SRCROOT=$ROOT ROOT_BINARY_DIR=$BASE OBJTOP=$BASE SYSROOT_DIR=$SYSROOT_DIR MAKEOBJDIRPREFIX=$MAKEOBJDIRPREFIX RAVYN_SDKROOT=$RAVYN_SDKROOT"
    export SUBDIR=""
    for v in $VARS; do
        val=$(env -u SUBDIR bmake $BM_ARGS -V "$v" 2>/dev/null || true)
        [ -n "$val" ] && export "$v=$val"
    done
    export LD="$TOOLS/ld64" HOST_LD="$TOOLS/ld64"
    export ROOT_SOURCE_DIR="$ROOT" SRCTOP="$ROOT" SRCROOT="$ROOT"
    export ROOT_BINARY_DIR="$BASE" OBJTOP="$BASE"
    export SHLIB_FULLVERSION=
    unset MACOSX_DEPLOYMENT_TARGET
    _deadline=$(( $(date +%s) + 1800 ))
    until mkdir "$COORD/buildlock" 2>/dev/null; do
        [ "$(date +%s)" -lt "$_deadline" ] || { echo "C100-build: FAIL buildlock busy >1800s" >&2; exit 1; }
        sleep 5
    done
    trap 'rm -rf "$COORD/buildlock"' EXIT INT TERM
    printf 'C100 %s C100-build\n' "$$" > "$COORD/buildlock/owner"
    SDKLIB="$RAVYN_SDKROOT/usr/lib/system/libsystem_m.dylib"
    if [ -f "$SDKLIB" ]; then cp -f "$SDKLIB" "$OUT/sdk-snap-libsystem_m.dylib"; fi
    K="$ROOT/Libraries/Libsystem/libsystem_m"
    OBJ="$MAKEOBJDIRPREFIX$K"
    rm -f "$OBJ/libsystem_m.dylib"
    (cd "$K" && env -u SUBDIR bmake $BM_ARGS -j4 "$OBJ/libsystem_m.dylib")
    if [ -f "$OUT/sdk-snap-libsystem_m.dylib" ]; then
        cp -f "$OUT/sdk-snap-libsystem_m.dylib" "$SDKLIB"
    fi
    file "$SYSROOT/usr/lib/system/libsystem_m.dylib"
    printf 'ARTIFACT %s %s\n' usr/lib/system/libsystem_m.dylib "$(shasum -a 256 "$SYSROOT/usr/lib/system/libsystem_m.dylib" | awk '{print $1}')"
    ;;
esac
echo "C100-build: PASS"
