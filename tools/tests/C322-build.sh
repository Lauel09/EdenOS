#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BASE=$(CDPATH= cd -- "$ROOT/../.." && pwd -P)
SRC=$ROOT
if [ -f "$BASE/EdenOS/Makefile" ]; then
    SRC=$BASE/EdenOS
fi
SDK=
for cand in "${RAVYN_SDKROOT:-}" "$SRC/out/arm64-sdk" "$BASE/out/arm64-sdk" \
    "$BASE/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk"; do
    if [ -n "$cand" ] && [ -d "$cand/usr/include" ]; then
        SDK=$cand
        break
    fi
done
SYSROOT=${SYSROOT:-$BASE/build/sysroot-C322}
OBJ=${MAKEOBJDIRPREFIX:-$BASE/build/out/arm64-obj-C322}
OUT=$BASE/out/C322
mkdir -p "$OUT/host" "$OUT/guest"
cd "$ROOT" || exit 1

CFLAGS="-O1 -Wall -Wextra -Wno-unused-parameter -Wno-deprecated-declarations -Wno-unused-function"

build_probes()
{
    xcrun clang $CFLAGS -o "$OUT/host/C322probe" tools/tests/C322-probe.c
    xcrun clang $CFLAGS -arch arm64 -mmacosx-version-min=26.0 \
        -o "$OUT/guest/C322probe" tools/tests/C322-probe.c
}

need_sdk()
{
    [ -n "$SDK" ] || { echo "C322-build: SKIP no SDK found" >&2; exit 2; }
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
        "$OUT/host/C322probe" > "$OUT/g1.txt"
        "$OUT/host/C322probe" > "$OUT/g2.txt"
        grep -v -E '^(c233\.thr\.task_threads|c273\.kq\.proc) ' "$OUT/g1.txt" > "$OUT/g1f.txt"
        grep -v -E '^(c233\.thr\.task_threads|c273\.kq\.proc) ' "$OUT/g2.txt" > "$OUT/g2f.txt"
        if diff -u "$OUT/g1f.txt" "$OUT/g2f.txt" >/dev/null; then
            break
        fi
        if [ "$_try" -ge 4 ]; then
            echo "C322-build: FAIL host output not deterministic" >&2
            diff -u "$OUT/g1f.txt" "$OUT/g2f.txt" | head -20 >&2
            exit 1
        fi
    done
    cp -f "$OUT/g1.txt" tools/tests/C322-probe.host.txt
    shasum -a 256 tools/tests/C322-probe.host.txt
    ;;
--check-host)
    build_probes
    "$OUT/host/C322probe" --check tools/tests/C322-probe.host.txt
    ;;
--libs)
    need_sdk
    mkdir -p "$SYSROOT" "$OBJ/tools"
    printf '#!/bin/sh\nunset MACOSX_DEPLOYMENT_TARGET\nn=\nfor a in "$@"; do\n    case "$a" in\n    --sysroot=*) n="$n -isysroot ${a#--sysroot=}" ;;\n    *) n="$n $a" ;;\n    esac\ndone\nexec xcrun clang --target=aarch64-apple-darwin -iframework %s/System/Library/Frameworks $n\n' "$SDK" > "$OBJ/tools/clang-arm64"
    chmod +x "$OBJ/tools/clang-arm64"
    CC=$OBJ/tools/clang-arm64
    BM_ARGS="TARGET_ARCH=arm64 ROOT_SOURCE_DIR=$SRC SRCTOP=$SRC SRCROOT=$SRC ROOT_BINARY_DIR=$BASE/build OBJTOP=$BASE/build SYSROOT_DIR=$SYSROOT MAKEOBJDIRPREFIX=$OBJ MK_AUTO_OBJ=yes RAVYN_SDKROOT=$SDK CC=$CC"
    export SUBDIR=""
    for v in MACOS_VERSION_MIN MACOSX_DEPLOYMENT_TARGET TARGET_TRIPLE MAKEOBJDIRPREFIX TOOLS CpuArch BuildArch ARCH_CONFIGS KERNEL_CONFIGS PROD_VERSION PROD_FAMILY DEVEL DARWIN_VERSION LLVM_VERSION_MAJOR LLVM_VERSION_MINOR LLVM_VERSION_PATCH LLVM_VERSION PROD_MAJOR PROD_MINOR PROD_PATCH DARWIN_MAJOR DARWIN_MINOR DARWIN_PATCH OPSYS MACHINE XNU_SOURCE_DIR KEXT_SOURCE_DIR SDK_SOURCE_DIR PLATFORM_SOURCE_DIR RAVYN_SDKROOT_MACOSX HOST_CC HOST_CXX HOST_LD; do
        val=$(env -u SUBDIR bmake $BM_ARGS -V "$v" 2>/dev/null || true)
        [ -n "$val" ] && export "$v=$val"
    done
    export ROOT_SOURCE_DIR="$SRC" SRCTOP="$SRC" SRCROOT="$SRC"
    export ROOT_BINARY_DIR="$BASE/build" OBJTOP="$BASE/build"
    export SYSROOT_DIR="$SYSROOT" RAVYN_SDKROOT="$SDK" CC
    export SHLIB_FULLVERSION=
    unset MACOSX_DEPLOYMENT_TARGET
    cd Libraries/Libsystem/libsystem_kernel
    env -u SUBDIR bmake $BM_ARGS
    shasum -a 256 "$SYSROOT/usr/lib/system/libsystem_kernel.dylib"
    ;;
--stage)
    build_probes
    mkdir -p "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share/C322"
    cp -f "$OUT/guest/C322probe" "$SYSROOT/usr/local/bin/C322-probe"
    cp -f tools/tests/C322-guest-run.sh "$SYSROOT/usr/local/bin/C322-guest-run.sh"
    chmod +x "$SYSROOT/usr/local/bin/C322-guest-run.sh"
    cp -f tools/tests/C322-probe.host.txt "$SYSROOT/usr/local/share/C322/C322-probe.host.txt"
    shasum -a 256 "$SYSROOT/usr/local/bin/C322-probe" \
        "$SYSROOT/usr/local/bin/C322-guest-run.sh" \
        "$SYSROOT/usr/local/share/C322/C322-probe.host.txt"
    ;;
*)
    echo "usage: C322-build.sh --build|--golden|--check-host|--libs|--stage" >&2
    exit 2
    ;;
esac
