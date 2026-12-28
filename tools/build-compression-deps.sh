#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
# build-compression-deps.sh -- Reproducible out-of-tree dual-arch (arm64 + amd64)
# builder for upstream lz4 (BSD-2-Clause) and upstream google/brotli (MIT),
# plus ensuring in-tree contrib/lzfse (BSD-3-Clause) is staged into sysroots.
#
# Output layout:
#   ../build/upstream-src/lz4
#   ../build/upstream-src/brotli
#   ../build/lz4-{arm64,amd64}/{lib/liblz4.a,include/lz4*.h}
#   ../build/brotli-{arm64,amd64}/{lib/libbrotli{common,enc,dec}.a,include/brotli/*.h}
#   ../build/sysroot-{arm64,amd64}/usr/{lib/liblzfse.a,include/lzfse.h} (from contrib/lzfse)
#
# Usage: tools/build-compression-deps.sh [--arch arm64|amd64|both] [--clean]
set -euo pipefail
. "$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)/lib/toolchain-env.sh"

BREW_PREFIX="${HOMEBREW_PREFIX:-}"
if [ -z "$BREW_PREFIX" ]; then
    if command -v brew >/dev/null 2>&1; then
        BREW_PREFIX="$(brew --prefix 2>/dev/null || true)"
    elif [ -x /opt/homebrew/bin/brew ]; then # probe
        BREW_PREFIX="$(/opt/homebrew/bin/brew --prefix 2>/dev/null || true)"
    elif [ -x /usr/local/bin/brew ]; then
        BREW_PREFIX="$(/usr/local/bin/brew --prefix 2>/dev/null || true)"
    fi
fi
_extra_path=""
[ -n "$BREW_PREFIX" ] && [ -d "$BREW_PREFIX/bin" ] && _extra_path="${_extra_path:+$_extra_path:}$BREW_PREFIX/bin"
[ -d /usr/local/bin ] && _extra_path="${_extra_path:+$_extra_path:}/usr/local/bin"
export PATH="${_extra_path:+$_extra_path:}${PATH:-/usr/bin:/bin:/usr/sbin:/sbin}:/usr/bin:/bin:/usr/sbin:/sbin"

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd -P)
BUILD_ROOT="${EDEN_BUILD_DIR:-${BUILD_ROOT:-$ROOT/../build}}"
mkdir -p "$BUILD_ROOT"
BUILD_ROOT=$(CDPATH= cd -- "$BUILD_ROOT" && pwd -P)
UPSTREAM_DIR="$BUILD_ROOT/upstream-src"
LZ4_SRC="$UPSTREAM_DIR/lz4"
BROTLI_SRC="$UPSTREAM_DIR/brotli"
HOST_SDK=${HOST_SDK:-$(eden_find_sdk)}

LZ4_REPO="https://github.com/lz4/lz4.git"
LZ4_TAG="v1.10.0"
BROTLI_REPO="https://github.com/google/brotli.git"
BROTLI_TAG="v1.1.0"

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
        -h|--help)
            echo "usage: $0 [--arch arm64|amd64|both] [--clean]"
            exit 0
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
    if [ ! -f "$LZ4_SRC/lib/lz4.h" ]; then
        echo "[fetch] Cloning upstream lz4 ${LZ4_TAG} (BSD-2-Clause)..."
        rm -rf "$LZ4_SRC"
        git clone --depth 1 --branch "$LZ4_TAG" "$LZ4_REPO" "$LZ4_SRC"
    else
        echo "[fetch] Using cached upstream lz4 at $LZ4_SRC"
    fi
    if [ ! -f "$BROTLI_SRC/c/include/brotli/encode.h" ]; then
        echo "[fetch] Cloning upstream google/brotli ${BROTLI_TAG} (MIT)..."
        rm -rf "$BROTLI_SRC"
        git clone --depth 1 --branch "$BROTLI_TAG" "$BROTLI_REPO" "$BROTLI_SRC"
    else
        echo "[fetch] Using cached upstream google/brotli at $BROTLI_SRC"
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

ensure_in_tree_lzfse() {
    local arch="$1"
    local clang_arch="$2"
    local sysroot="$BUILD_ROOT/sysroot-${arch}"
    if [ "$CLEAN_BUILD" -eq 1 ] || [ ! -f "$sysroot/usr/lib/liblzfse.a" ] || [ ! -f "$sysroot/usr/include/lzfse.h" ]; then
        echo "[build] contrib/lzfse (${arch} / ${clang_arch})..."
        make -C "$ROOT/contrib/lzfse" TARGET_ARCH="$arch" ROOT_BINARY_DIR="$BUILD_ROOT" install
    else
        echo "[reuse] Using staged in-tree contrib/lzfse at $sysroot/usr/lib/liblzfse.a"
    fi
    verify_static_arch "$sysroot/usr/lib/liblzfse.a" "$clang_arch"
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

    # 1. Reuse in-tree contrib/lzfse (no duplicate vendoring)
    ensure_in_tree_lzfse "$arch" "$clang_arch"

    # 2. Build lz4 (BSD-2-Clause)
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

    # 3. Build google/brotli (MIT, v1.1.0) -> libbrotlicommon.a, libbrotlienc.a, libbrotlidec.a
    local brotli_out="$BUILD_ROOT/brotli-${arch}"
    local brotli_obj="$brotli_out/obj"
    if [ "$CLEAN_BUILD" -eq 1 ]; then rm -rf "$brotli_out"; fi
    mkdir -p "$brotli_out/lib" "$brotli_out/include/brotli" \
             "$brotli_obj/common" "$brotli_obj/enc" "$brotli_obj/dec"

    echo "[build] google/brotli (${arch} / ${clang_arch})..."
    local brotli_cflags="$cflags -I$BROTLI_SRC/c/include"

    local common_objs=()
    for src in "$BROTLI_SRC"/c/common/*.c; do
        local base
        base=$(basename "$src")
        local obj="$brotli_obj/common/${base%.c}.o"
        clang $brotli_cflags -c "$src" -o "$obj"
        common_objs+=("$obj")
    done
    rm -f "$brotli_out/lib/libbrotlicommon.a"
    ar rcs "$brotli_out/lib/libbrotlicommon.a" "${common_objs[@]}"
    ranlib "$brotli_out/lib/libbrotlicommon.a"
    verify_static_arch "$brotli_out/lib/libbrotlicommon.a" "$clang_arch"

    local enc_objs=()
    for src in "$BROTLI_SRC"/c/enc/*.c; do
        local base
        base=$(basename "$src")
        local obj="$brotli_obj/enc/${base%.c}.o"
        clang $brotli_cflags -c "$src" -o "$obj"
        enc_objs+=("$obj")
    done
    rm -f "$brotli_out/lib/libbrotlienc.a"
    ar rcs "$brotli_out/lib/libbrotlienc.a" "${enc_objs[@]}"
    ranlib "$brotli_out/lib/libbrotlienc.a"
    verify_static_arch "$brotli_out/lib/libbrotlienc.a" "$clang_arch"

    local dec_objs=()
    for src in "$BROTLI_SRC"/c/dec/*.c; do
        local base
        base=$(basename "$src")
        local obj="$brotli_obj/dec/${base%.c}.o"
        clang $brotli_cflags -c "$src" -o "$obj"
        dec_objs+=("$obj")
    done
    rm -f "$brotli_out/lib/libbrotlidec.a"
    ar rcs "$brotli_out/lib/libbrotlidec.a" "${dec_objs[@]}"
    ranlib "$brotli_out/lib/libbrotlidec.a"
    verify_static_arch "$brotli_out/lib/libbrotlidec.a" "$clang_arch"

    cp -f "$BROTLI_SRC"/c/include/brotli/*.h "$brotli_out/include/brotli/"
}

fetch_sources
if [ "$ARCH_MODE" = "both" ] || [ "$ARCH_MODE" = "arm64" ]; then
    build_arch arm64
fi
if [ "$ARCH_MODE" = "both" ] || [ "$ARCH_MODE" = "amd64" ]; then
    build_arch amd64
fi

echo "PASS: build-compression-deps.sh (${ARCH_MODE}) completed."
