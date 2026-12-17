#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BASE=
for cand in ${RAVYN_BUILD:-} "$ROOT/../../../build" "$ROOT/../../build" "$ROOT/../build"; do
    if [ -n "$cand" ] && [ -d "$cand/Developer/Platforms/ravynOS.platform/Developer/SDKs" ]; then
        BASE=$(CDPATH= cd -- "$cand" && pwd -P)
        break
    fi
done
SYSROOT=${BASE:-}/sysroot-C317
COORD=${BASE:-}/../coord
need_base()
{
    [ -n "$BASE" ] || { echo "C317-build: SKIP no build tree" >&2; exit 2; }
}
OUT=$ROOT/../../out/C317
[ -d "$ROOT/../../out" ] || OUT=$ROOT/out/C317
mkdir -p "$OUT/host" "$OUT/guest"
cd "$ROOT" || exit 1

CFLAGS="-O1 -Wall -Wextra -Wno-unused-parameter -Wno-deprecated-declarations -Wno-unused-function"

build_probes()
{
    xcrun clang $CFLAGS -o "$OUT/host/C317probe" tools/tests/C317-probe.c
    xcrun clang $CFLAGS -arch arm64 -mmacosx-version-min=26.0 \
        -o "$OUT/guest/C317probe" tools/tests/C317-probe.c
}

lock()
{
    _deadline=$(( $(date +%s) + 1800 ))
    until mkdir "$COORD/buildlock" 2>/dev/null; do
        [ "$(date +%s)" -lt "$_deadline" ] || { echo "C317-build: FAIL buildlock busy >1800s" >&2; exit 1; }
        sleep 2
    done
    trap 'rm -rf "$COORD/buildlock"' EXIT INT TERM
    printf 'C317 %s C317-build\n' "$$" > "$COORD/buildlock/owner"
}

case "${1:-}" in
--build)
    build_probes
    ;;
--golden)
    build_probes
    _try=0
    while :; do
        _try=$((_try + 1))
        "$OUT/host/C317probe" > "$OUT/g1.txt"
        "$OUT/host/C317probe" > "$OUT/g2.txt"
        grep -v -E '^(c233\.thr\.task_threads|c273\.kq\.proc) ' "$OUT/g1.txt" > "$OUT/g1f.txt"
        grep -v -E '^(c233\.thr\.task_threads|c273\.kq\.proc) ' "$OUT/g2.txt" > "$OUT/g2f.txt"
        if diff -u "$OUT/g1f.txt" "$OUT/g2f.txt" >/dev/null; then
            break
        fi
        if [ "$_try" -ge 4 ]; then
            echo "C317-build: FAIL host output not deterministic" >&2
            diff -u "$OUT/g1f.txt" "$OUT/g2f.txt" | head -20 >&2
            exit 1
        fi
    done
    cp -f "$OUT/g1.txt" tools/tests/C317-probe.host.txt
    shasum -a 256 tools/tests/C317-probe.host.txt
    ;;
--check-host)
    build_probes
    "$OUT/host/C317probe" --check tools/tests/C317-probe.host.txt
    ;;
--sysroot)
    need_base
    lock
    if [ ! -d "$SYSROOT" ]; then
        cp -cR "$BASE/sysroot-arm64" "$SYSROOT"
    fi
    du -sh "$SYSROOT"
    ;;
--libs)
    need_base
    export TARGET_ARCH=arm64
    export MAKEOBJDIRPREFIX="$BASE/out/arm64-obj-C317"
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
    lock
    (cd Libraries/Libsystem/libsystem_kernel && env -u SUBDIR bmake $BM_ARGS)
    shasum -a 256 "$SYSROOT/usr/lib/system/libsystem_kernel.dylib"
    ;;
--stage)
    need_base
    build_probes
    lock
    mkdir -p "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share/C317"
    cp -f "$OUT/guest/C317probe" "$SYSROOT/usr/local/bin/C317-probe"
    cp -f tools/tests/C317-guest-run.sh "$SYSROOT/usr/local/bin/C317-guest-run.sh"
    chmod +x "$SYSROOT/usr/local/bin/C317-guest-run.sh"
    cp -f tools/tests/C317-probe.host.txt "$SYSROOT/usr/local/share/C317/C317-probe.host.txt"
    shasum -a 256 "$SYSROOT/usr/local/bin/C317-probe" \
        "$SYSROOT/usr/local/bin/C317-guest-run.sh" \
        "$SYSROOT/usr/local/share/C317/C317-probe.host.txt"
    ;;
*)
    echo "usage: C317-build.sh --build|--golden|--check-host|--sysroot|--libs|--stage" >&2
    exit 2
    ;;
esac
