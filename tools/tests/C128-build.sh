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
[ -n "$BASE" ] || { echo "C128-build: SKIP no build tree" >&2; exit 2; }
SYSROOT=$BASE/sysroot-C128
COORD=$BASE/../coord
OUT=$BASE/../out/C128
mkdir -p "$OUT/host" "$OUT/guest"
cd "$ROOT" || exit 1

CFLAGS="-O1 -Wall -Wextra -Wno-unused-parameter -Wno-deprecated-declarations -Wno-unused-function"
xcrun clang $CFLAGS -o "$OUT/host/C128probe" tools/tests/C128-kprobe.c
xcrun clang $CFLAGS -arch arm64 -mmacosx-version-min=26.0 \
    -o "$OUT/guest/C128probe" tools/tests/C128-kprobe.c

case "${1:-}" in
--golden)
    "$OUT/host/C128probe" > "$OUT/g1.txt"
    "$OUT/host/C128probe" > "$OUT/g2.txt"
    diff -u "$OUT/g1.txt" "$OUT/g2.txt" >/dev/null || {
        echo "C128-build: FAIL host output not deterministic" >&2
        diff -u "$OUT/g1.txt" "$OUT/g2.txt" | head -20 >&2
        exit 1
    }
    cp -f "$OUT/g1.txt" tools/tests/C128-kprobe.host.txt
    shasum -a 256 tools/tests/C128-kprobe.host.txt
    ;;
--check-host)
    cp -f tools/tests/C128-kprobe.host.txt "$OUT/host-golden.txt"
    "$OUT/host/C128probe" --check "$OUT/host-golden.txt"
    "$OUT/host/C128probe" --check "$OUT/host-golden.txt"
    ;;
--stage)
    _deadline=$(( $(date +%s) + 900 ))
    until mkdir "$COORD/buildlock" 2>/dev/null; do
        [ "$(date +%s)" -lt "$_deadline" ] || { echo "C128-build: FAIL buildlock busy >900s" >&2; exit 1; }
        sleep 2
    done
    trap 'rm -rf "$COORD/buildlock"' EXIT INT TERM
    printf 'C128 %s C128-build\n' "$$" > "$COORD/buildlock/owner"
    for d in C123 C35 C45 C99 C128; do
        mkdir -p "$SYSROOT/usr/local/share/$d"
    done
    mkdir -p "$SYSROOT/usr/local/bin"
    cp -f "$OUT/guest/C128probe" "$SYSROOT/usr/local/bin/C128-kprobe"
    cp -f tools/tests/C128-kprobe.host.txt "$SYSROOT/usr/local/share/C128/C128-kprobe.host.txt"
    cp -f "$BASE/sysroot-arm64/usr/local/bin/C123-kprobe" "$SYSROOT/usr/local/bin/C123-kprobe"
    cp -f "$BASE/sysroot-arm64/usr/local/share/C123/C123-kprobe.host.txt" "$SYSROOT/usr/local/share/C123/C123-kprobe.host.txt"
    cp -f tools/tests/C123-kprobe.variants.txt "$SYSROOT/usr/local/share/C123/C123-kprobe.variants.txt"
    cp -f "$BASE/sysroot-arm64/usr/local/bin/C35probe" "$SYSROOT/usr/local/bin/C35probe"
    cp -f "$BASE/sysroot-arm64/usr/local/share/C35/C35-golden.txt" "$SYSROOT/usr/local/share/C35/C35-golden.txt"
    cp -f "$BASE/sysroot-arm64/usr/local/share/C35/C35-variants.txt" "$SYSROOT/usr/local/share/C35/C35-variants.txt"
    cp -f "$BASE/sysroot-arm64/usr/local/bin/C45probe" "$SYSROOT/usr/local/bin/C45probe"
    cp -f "$BASE/sysroot-arm64/usr/local/share/C45/C45-golden.txt" "$SYSROOT/usr/local/share/C45/C45-golden.txt"
    cp -f "$BASE/sysroot-arm64/usr/local/share/C45/C45-variants.txt" "$SYSROOT/usr/local/share/C45/C45-variants.txt"
    cp -f "$BASE/sysroot-arm64/usr/local/bin/C99probe" "$SYSROOT/usr/local/bin/C99probe"
    cp -f "$BASE/sysroot-arm64/usr/local/share/C99/C99-golden.txt" "$SYSROOT/usr/local/share/C99/C99-golden.txt"
    shasum -a 256 "$SYSROOT/usr/lib/system/libcopyfile.dylib" \
        "$SYSROOT/usr/local/bin/C128-kprobe" \
        "$SYSROOT/usr/local/share/C128/C128-kprobe.host.txt" \
        "$SYSROOT/usr/local/bin/C123-kprobe" \
        "$SYSROOT/usr/local/share/C123/C123-kprobe.host.txt" \
        "$SYSROOT/usr/local/share/C123/C123-kprobe.variants.txt" \
        "$SYSROOT/usr/local/bin/C35probe" \
        "$SYSROOT/usr/local/share/C35/C35-golden.txt" \
        "$SYSROOT/usr/local/share/C35/C35-variants.txt" \
        "$SYSROOT/usr/local/bin/C45probe" \
        "$SYSROOT/usr/local/share/C45/C45-golden.txt" \
        "$SYSROOT/usr/local/share/C45/C45-variants.txt" \
        "$SYSROOT/usr/local/bin/C99probe" \
        "$SYSROOT/usr/local/share/C99/C99-golden.txt"
    ;;
--libs)
    export TARGET_ARCH=arm64
    SRC_TOP=${C128_SRC_OVERRIDE:-$ROOT}
    export MAKEOBJDIRPREFIX="$BASE/out/arm64-obj-C128"
    export SYSROOT_DIR="$SYSROOT"
    if [ ! -d "$OUT/sdk" ]; then
        cp -cR "$BASE/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk" "$OUT/sdk"
    fi
    export RAVYN_SDKROOT="$OUT/sdk"
    export MAKESYSPATH="$ROOT/BSD/share/mk"
    mkdir -p "$MAKEOBJDIRPREFIX/tools"
    TC="$BASE/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain"
    printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nexec "%s/usr/bin/clang" --target=aarch64-apple-darwin "$@"\n' "$TC" > "$MAKEOBJDIRPREFIX/tools/clang-arm64"
    chmod +x "$MAKEOBJDIRPREFIX/tools/clang-arm64"
    export CC="$MAKEOBJDIRPREFIX/tools/clang-arm64"
    VARS="ROOT_SOURCE_DIR ROOT_BINARY_DIR TARGET_ARCH ARCH_CONFIGS KERNEL_CONFIGS PROD_VERSION PROD_FAMILY DEVEL DARWIN_VERSION LLVM_VERSION_MAJOR LLVM_VERSION_MINOR LLVM_VERSION_PATCH LLVM_VERSION PROD_MAJOR PROD_MINOR PROD_PATCH DARWIN_MAJOR DARWIN_MINOR DARWIN_PATCH MACOS_VERSION_MIN MACOSX_DEPLOYMENT_TARGET RUNTIME_SPEC_PATH OPSYS MACHINE BuildArch CpuArch XNU_SOURCE_DIR KEXT_SOURCE_DIR SDK_SOURCE_DIR PLATFORM_SOURCE_DIR RAVYN_SDKROOT RAVYN_SDKROOT_MACOSX SYSROOT_DIR TARGET_TRIPLE MAKEOBJDIRPREFIX TOOLCHAIN TOOLS SRCTOP OBJTOP SRCROOT OBJROOT MK_AUTO_OBJ MK_UNIFIED_OBJDIR HOST_CC HOST_CXX HOST_LD"
    BM_ARGS="TARGET_ARCH=arm64 ROOT_SOURCE_DIR=$SRC_TOP SRCTOP=$SRC_TOP SRCROOT=$SRC_TOP ROOT_BINARY_DIR=$BASE OBJTOP=$BASE SYSROOT_DIR=$SYSROOT_DIR MAKEOBJDIRPREFIX=$MAKEOBJDIRPREFIX RAVYN_SDKROOT=$RAVYN_SDKROOT"
    export SUBDIR=""
    for v in $VARS; do
        val=$(env -u SUBDIR bmake $BM_ARGS -V "$v" 2>/dev/null || true)
        [ -n "$val" ] && export "$v=$val"
    done
    export LD="$TOOLS/ld64" HOST_LD="$TOOLS/ld64"
    export ROOT_SOURCE_DIR="$SRC_TOP" SRCTOP="$SRC_TOP" SRCROOT="$SRC_TOP"
    export ROOT_BINARY_DIR="$BASE" OBJTOP="$BASE"
    export SHLIB_FULLVERSION=
    unset MACOSX_DEPLOYMENT_TARGET
    _deadline=$(( $(date +%s) + 900 ))
    until mkdir "$COORD/buildlock" 2>/dev/null; do
        [ "$(date +%s)" -lt "$_deadline" ] || { echo "C128-build: FAIL buildlock busy >900s" >&2; exit 1; }
        sleep 2
    done
    trap 'rm -rf "$COORD/buildlock"' EXIT INT TERM
    printf 'C128 %s C128-build\n' "$$" > "$COORD/buildlock/owner"
    (cd Libraries/Libsystem/copyfile && env -u SUBDIR bmake $BM_ARGS)
    shasum -a 256 "$SYSROOT/usr/lib/system/libcopyfile.dylib"
    ;;
esac
echo "C128-build: PASS"
