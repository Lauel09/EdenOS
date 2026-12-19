#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
# build-compression-deps.sh -- Reproducible out-of-tree dual-arch (arm64 + amd64)
# builder for upstream Apple lzfse (BSD-3-Clause) and upstream lz4 (BSD-2-Clause).
#
# Output layout:
#   /Users/ariya/eden-os/build/upstream-src/lzfse
#   /Users/ariya/eden-os/build/upstream-src/lz4
#   /Users/ariya/eden-os/build/lzfse-{arm64,amd64}/{lib/liblzfse.a,include/lzfse.h}
#   /Users/ariya/eden-os/build/lz4-{arm64,amd64}/{lib/liblz4.a,include/lz4*.h}
#
# Usage: tools/build-compression-deps.sh [--arch arm64|amd64|both] [--clean]
set -euo pipefail

export PATH="/opt/homebrew/bin:/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin"

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd -P)
BUILD_ROOT=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
UPSTREAM_DIR="$BUILD_ROOT/upstream-src"
LZFSE_SRC="$UPSTREAM_DIR/lzfse"
LZ4_SRC="$UPSTREAM_DIR/lz4"
HOST_SDK=${HOST_SDK:-$(xcrun --show-sdk-path)}

LZFSE_REPO="https://github.com/lzfse/lzfse.git"
LZFSE_TAG="lzfse-1.0"
LZ4_REPO="https://github.com/lz4/lz4.git"
LZ4_TAG="v1.10.0"

ARCH_MODE="both"
CLEAN_BUILD=0

while [ $# -gt 0 ]; do
    case "$1" in
        --arch)
            shift
            [ $# -gt 0 ] || { echo "usage: $0 [--arch arm64|amd64|both] [--clean]" >&2; exit 2; }
            ARCH_MODE="$1"
            ;;
        --arch=*)
            ARCH_MODE="${1#--arch=}"
            ;;
        --clean)
            CLEAN_BUILD=1
            ;;
        *)
            echo "usage: $0 [--arch arm64|amd64|both] [--clean]" >&2
            exit 2
            ;;
    esac
    shift
done

case "$ARCH_MODE" in
    arm64|amd64|both) ;;
    *) echo "FAIL: unsupported --arch '$ARCH_MODE' (expected arm64|amd64|both)" >&2; exit 2 ;;
esac

fetch_sources() {
    mkdir -p "$UPSTREAM_DIR"
    if [ ! -f "$LZFSE_SRC/src/lzfse.h" ]; then
        echo "[fetch] Cloning upstream Apple lzfse ${LZFSE_TAG} (BSD-3-Clause)..."
        rm -rf "$LZFSE_SRC"
        git clone --depth 1 --branch "$LZFSE_TAG" "$LZFSE_REPO" "$LZFSE_SRC"
    else
        echo "[fetch] Using cached upstream lzfse at $LZFSE_SRC"
    fi
    if [ ! -f "$LZ4_SRC/lib/lz4.h" ]; then
        echo "[fetch] Cloning upstream lz4 ${LZ4_TAG} (BSD-2-Clause)..."
        rm -rf "$LZ4_SRC"
        git clone --depth 1 --branch "$LZ4_TAG" "$LZ4_REPO" "$LZ4_SRC"
    else
        echo "[fetch] Using cached upstream lz4 at $LZ4_SRC"
    fi
}

verify_static_arch() {
    local lib="$1" want="$2" got
    got=$(lipo -archs "$lib" 2>/dev/null || true)
    if [ "$got" != "$want" ]; then
        echo "FAIL: $lib lipo -archs='$got' expected='$want'" >&2
        exit 1
    fi
    printf "  OK  %-55s arch=%s\n" "${lib#$BUILD_ROOT/}" "$got"
}

build_arch() {
    local arch="$1"
    local clang_arch extra_flags
    if [ "$arch" = "arm64" ]; then
        clang_arch="arm64"
        extra_flags=""
    else
        clang_arch="x86_64"
        extra_flags="-mno-avx -mno-avx2"
    fi

    local cflags="-arch ${clang_arch} -isysroot ${HOST_SDK} -mmacosx-version-min=10.15 -O2 -fPIC -fvisibility=hidden ${extra_flags}"

    # 1. Build lzfse
    local lzfse_out="$BUILD_ROOT/lzfse-${arch}"
    local lzfse_obj="$lzfse_out/obj"
    if [ "$CLEAN_BUILD" -eq 1 ]; then rm -rf "$lzfse_out"; fi
    mkdir -p "$lzfse_out/lib" "$lzfse_out/include" "$lzfse_obj"

    echo "[build] lzfse (${arch} / ${clang_arch})..."
    local lzfse_objs=()
    for src in "$LZFSE_SRC"/src/*.c; do
        local base
        base=$(basename "$src")
        if [ "$base" = "lzfse_main.c" ]; then
            continue
        fi
        local obj="$lzfse_obj/${base%.c}.o"
        clang $cflags -I"$LZFSE_SRC/src" -c "$src" -o "$obj"
        lzfse_objs+=("$obj")
    done
    rm -f "$lzfse_out/lib/liblzfse.a"
    ar rcs "$lzfse_out/lib/liblzfse.a" "${lzfse_objs[@]}"
    ranlib "$lzfse_out/lib/liblzfse.a"
    cp -f "$LZFSE_SRC/src/lzfse.h" "$lzfse_out/include/lzfse.h"
    verify_static_arch "$lzfse_out/lib/liblzfse.a" "$clang_arch"

    # 2. Build lz4
    local lz4_out="$BUILD_ROOT/lz4-${arch}"
    local lz4_obj="$lz4_out/obj"
    if [ "$CLEAN_BUILD" -eq 1 ]; then rm -rf "$lz4_out"; fi
    mkdir -p "$lz4_out/lib" "$lz4_out/include" "$lz4_obj"

    echo "[build] lz4 (${arch} / ${clang_arch})..."
    local lz4_objs=()
    for base in lz4.c lz4hc.c lz4frame.c xxhash.c; do
        local src="$LZ4_SRC/lib/$base"
        local obj="$lz4_obj/${base%.c}.o"
        clang $cflags -DXXH_NAMESPACE=LZ4_ -I"$LZ4_SRC/lib" -c "$src" -o "$obj"
        lz4_objs+=("$obj")
    done
    rm -f "$lz4_out/lib/liblz4.a"
    ar rcs "$lz4_out/lib/liblz4.a" "${lz4_objs[@]}"
    ranlib "$lz4_out/lib/liblz4.a"
    for hdr in lz4.h lz4hc.h lz4frame.h lz4frame_static.h; do
        [ -f "$LZ4_SRC/lib/$hdr" ] && cp -f "$LZ4_SRC/lib/$hdr" "$lz4_out/include/$hdr"
    done
    verify_static_arch "$lz4_out/lib/liblz4.a" "$clang_arch"
}

fetch_sources
if [ "$ARCH_MODE" = "both" ] || [ "$ARCH_MODE" = "arm64" ]; then
    build_arch arm64
fi
if [ "$ARCH_MODE" = "both" ] || [ "$ARCH_MODE" = "amd64" ]; then
    build_arch amd64
fi

echo "PASS: build-compression-deps.sh (${ARCH_MODE}) completed."
