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
[ -n "$BASE" ] || { echo "C101-build: SKIP no build tree" >&2; exit 2; }
SYSROOT=$BASE/sysroot-C101
COORD=$BASE/../coord
OUT=${C101_OUT:-$ROOT/out/C101}
PROBES="probe strprobe rxprobe wprobe tprobe"
mkdir -p "$OUT/host" "$OUT/guest"
cd "$ROOT" || exit 1

build_probes()
{
    for p in $PROBES; do
        xcrun clang -O1 -Wall -Wno-unused-function -Wno-deprecated-declarations \
            -o "$OUT/host/C101-$p" "tools/tests/C101-$p.c"
        xcrun clang -O1 -Wall -Wno-unused-function -Wno-deprecated-declarations \
            -arch arm64 -mmacosx-version-min=26.0 \
            -o "$OUT/guest/C101-$p" "tools/tests/C101-$p.c"
    done
}

lock()
{
    _deadline=$(( $(date +%s) + 900 ))
    until mkdir "$COORD/buildlock" 2>/dev/null; do
        [ "$(date +%s)" -lt "$_deadline" ] || { echo "C101-build: FAIL buildlock busy >900s" >&2; exit 1; }
        sleep 2
    done
    trap 'rm -rf "$COORD/buildlock"' EXIT INT TERM
    printf 'C101 %s C101-build\n' "$$" > "$COORD/buildlock/owner"
}

case "${1:-}" in
--build)
    build_probes
    ;;
--golden)
    build_probes
    for p in $PROBES; do
        "$OUT/host/C101-$p" > "$OUT/$p.g1.txt" 2>/dev/null
        "$OUT/host/C101-$p" > "$OUT/$p.g2.txt" 2>/dev/null
        diff -u "$OUT/$p.g1.txt" "$OUT/$p.g2.txt" >/dev/null || {
            echo "C101-build: FAIL $p host output not deterministic" >&2
            diff -u "$OUT/$p.g1.txt" "$OUT/$p.g2.txt" | head -20 >&2
            exit 1
        }
        cp -f "$OUT/$p.g1.txt" "tools/tests/C101-$p.host.txt"
        shasum -a 256 "tools/tests/C101-$p.host.txt"
    done
    ;;
--check-host)
    build_probes
    for p in $PROBES; do
        if [ -f "tools/tests/C101-$p.variants.txt" ]; then
            "$OUT/host/C101-$p" --check "tools/tests/C101-$p.host.txt" \
                "tools/tests/C101-$p.variants.txt"
        else
            "$OUT/host/C101-$p" --check "tools/tests/C101-$p.host.txt"
        fi
    done
    ;;
--stage)
    lock
    mkdir -p "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share/C101"
    for p in $PROBES; do
        cp -f "$OUT/guest/C101-$p" "$SYSROOT/usr/local/bin/C101-$p"
        cp -f "tools/tests/C101-$p.host.txt" "$SYSROOT/usr/local/share/C101/C101-$p.host.txt"
        if [ -f "tools/tests/C101-$p.variants.txt" ]; then
            cp -f "tools/tests/C101-$p.variants.txt" "$SYSROOT/usr/local/share/C101/C101-$p.variants.txt"
        fi
    done
    shasum -a 256 "$SYSROOT/usr/local/bin/C101-probe" \
        "$SYSROOT/usr/local/share/C101/C101-probe.host.txt" \
        "$SYSROOT/usr/local/share/C101/C101-probe.variants.txt" \
        "$SYSROOT/usr/local/bin/C101-strprobe" \
        "$SYSROOT/usr/local/share/C101/C101-strprobe.host.txt" \
        "$SYSROOT/usr/local/bin/C101-rxprobe" \
        "$SYSROOT/usr/local/share/C101/C101-rxprobe.host.txt" \
        "$SYSROOT/usr/local/bin/C101-wprobe" \
        "$SYSROOT/usr/local/share/C101/C101-wprobe.host.txt" \
        "$SYSROOT/usr/local/bin/C101-tprobe" \
        "$SYSROOT/usr/local/share/C101/C101-tprobe.host.txt"
    ;;
--libs)
    export TARGET_ARCH=arm64
    export MAKEOBJDIRPREFIX="$BASE/out/arm64-obj-C101"
    export SYSROOT_DIR="$SYSROOT"
    export RAVYN_SDKROOT="$BASE/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
    export MAKESYSPATH="$ROOT/BSD/share/mk"
    mkdir -p "$MAKEOBJDIRPREFIX/tools"
    TC="$BASE/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain"
    printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s/usr/bin/clang" --target=aarch64-apple-darwin "$@"\n' "$TC" > "$MAKEOBJDIRPREFIX/tools/clang-arm64"
    chmod +x "$MAKEOBJDIRPREFIX/tools/clang-arm64"
    export CC="$MAKEOBJDIRPREFIX/tools/clang-arm64"
    VARS="ROOT_SOURCE_DIR ROOT_BINARY_DIR TARGET_ARCH ARCH_CONFIGS KERNEL_CONFIGS PROD_VERSION PROD_FAMILY DEVEL DARWIN_VERSION LLVM_VERSION_MAJOR LLVM_VERSION_MINOR LLVM_VERSION_PATCH LLVM_VERSION PROD_MAJOR PROD_MINOR PROD_PATCH DARWIN_MAJOR DARWIN_MINOR DARWIN_PATCH MACOS_VERSION_MIN MACOSX_DEPLOYMENT_TARGET RUNTIME_SPEC_PATH OPSYS MACHINE BuildArch CpuArch XNU_SOURCE_DIR KEXT_SOURCE_DIR SDK_SOURCE_DIR PLATFORM_SOURCE_DIR RAVYN_SDKROOT RAVYN_SDKROOT_MACOSX SYSROOT_DIR TARGET_TRIPLE MAKEOBJDIRPREFIX TOOLCHAIN TOOLS SRCTOP OBJTOP SRCROOT OBJROOT MK_AUTO_OBJ MK_UNIFIED_OBJDIR HOST_CC HOST_CXX HOST_LD"
    BM_ARGS="TARGET_ARCH=arm64 ROOT_SOURCE_DIR=$ROOT SRCTOP=$ROOT SRCROOT=$ROOT ROOT_BINARY_DIR=$BASE OBJTOP=$BASE SYSROOT_DIR=$SYSROOT MAKEOBJDIRPREFIX=$MAKEOBJDIRPREFIX RAVYN_SDKROOT=$RAVYN_SDKROOT"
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
    (cd "Libraries/Libsystem/libsystem_c" && env -u SUBDIR bmake $BM_ARGS)
    shasum -a 256 "$SYSROOT/usr/lib/system/libsystem_c.dylib"
    ;;
esac
echo "C101-build: PASS"
