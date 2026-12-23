#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
# build-vimage-deps.sh -- Reproducible out-of-tree dual-arch (arm64 + amd64)
# builder for upstream libyuv (BSD-3-Clause, Chromium/Google).
#
# Output layout (relative to repo parent ../build):
#   ../build/upstream-src/libyuv
#   ../build/third_party/vimage-deps-{arm64,amd64}/
#     lib/libyuv.a
#     include/libyuv.h
#     include/libyuv/*.h
#
# Usage: tools/build-vimage-deps.sh [--arch arm64|amd64|both] [--clean]
set -euo pipefail
. "$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)/lib/toolchain-env.sh"

export PATH="$PATH:/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin"

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd -P)
BUILD_ROOT=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
UPSTREAM_DIR="$BUILD_ROOT/upstream-src"
LIBYUV_SRC="$UPSTREAM_DIR/libyuv"
HOST_SDK=${HOST_SDK:-$(eden_find_sdk)}

LIBYUV_REPO="https://chromium.googlesource.com/libyuv/libyuv"
LIBYUV_FALLBACK_REPO="https://github.com/lemenkov/libyuv.git"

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
    if [ ! -f "$LIBYUV_SRC/include/libyuv.h" ]; then
        echo "[fetch] Cloning upstream libyuv (BSD-3-Clause)..."
        rm -rf "$LIBYUV_SRC"
        if ! git clone --depth 1 "$LIBYUV_REPO" "$LIBYUV_SRC"; then
            echo "[fetch] Primary clone failed, trying fallback mirror..."
            rm -rf "$LIBYUV_SRC"
            git clone --depth 1 "$LIBYUV_FALLBACK_REPO" "$LIBYUV_SRC"
        fi
    else
        echo "[fetch] Using cached upstream libyuv at $LIBYUV_SRC"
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
    local out_dir="$BUILD_ROOT/third_party/vimage-deps-${arch}"
    local bdir="$BUILD_ROOT/third_party/libyuv-build-${arch}"

    if [ "$CLEAN_BUILD" -eq 1 ]; then
        rm -rf "$out_dir" "$bdir"
    fi
    mkdir -p "$out_dir/lib" "$out_dir/include/libyuv" "$bdir/obj"

    if [ "$arch" = "arm64" ]; then
        clang_arch="arm64"
        extra_flags="-arch arm64 -isysroot ${HOST_SDK} -mmacosx-version-min=11.0 -O2 -fPIC -fvisibility=hidden -fvisibility-inlines-hidden -fno-exceptions -fno-rtti -DLIBYUV_UNLIMITED_DATA=1 -DLIBYUV_DISABLE_SVE=1 -DLIBYUV_DISABLE_SME=1 -DLIBYUV_DISABLE_NEON_DOTPROD=1 -DLIBYUV_DISABLE_NEON_I8MM=1"
    else
        clang_arch="x86_64"
        mkdir -p "$bdir/override/include/libyuv"
        cat > "$bdir/override/include/libyuv/cpu_support.h" << 'EOF'
#ifndef EDEN_LIBYUV_CPU_SUPPORT_OVERRIDE_H_
#define EDEN_LIBYUV_CPU_SUPPORT_OVERRIDE_H_
#include_next "libyuv/cpu_support.h"
#undef CLANG_HAS_AVX2
#undef GCC_HAS_AVX2
#undef VISUALC_HAS_AVX2
#undef CLANG_HAS_AVX512
#undef GCC_HAS_AVX512
#undef VISUALC_HAS_AVX512
#undef CLANG_HAS_ACEV1
#undef GCC_HAS_ACEV1
#endif
EOF
        extra_flags="-arch x86_64 -isysroot ${HOST_SDK} -mmacosx-version-min=11.0 -O2 -fPIC -fvisibility=hidden -fvisibility-inlines-hidden -fno-exceptions -fno-rtti -msse2 -mssse3 -mno-avx -mno-avx2 -mno-fma -mno-f16c -I${bdir}/override/include -DLIBYUV_UNLIMITED_DATA=1 -DLIBYUV_DISABLE_AVX2=1 -DLIBYUV_DISABLE_AVX512BW=1 -DLIBYUV_DISABLE_AVX512VL=1 -DLIBYUV_DISABLE_AVX512VNNI=1 -DLIBYUV_DISABLE_AVX512VBMI=1 -DLIBYUV_DISABLE_AVX10=1 -DLIBYUV_DISABLE_F16C=1 -DLIBYUV_DISABLE_FMA3=1"
    fi

    echo "[build] libyuv (${arch} / ${clang_arch})..."

    # Compile all upstream libyuv source/*.cc files directly (excluding JPEG decoder
    # files which depend on external libjpeg) with strict hidden visibility and
    # no C++ exceptions/RTTI so libyuv.a has zero libc++ runtime dependencies.
    local -a objs=()
    local -a pids=()
    local max_jobs
    max_jobs=$(sysctl -n hw.ncpu 2>/dev/null || echo 4)

    for src in "$LIBYUV_SRC"/source/*.cc; do
        local base
        base=$(basename "$src" .cc)
        case "$base" in
            mjpeg_decoder|mjpeg_validate|convert_jpeg|row_lasx|row_lsx|row_rvv|scale_rvv|rotate_lsx|rotate_lasx|row_sve|row_sme)
                continue
                ;;
        esac
        local compile_src="$src"
        if [ "$arch" = "amd64" ] && [ "$base" = "cpu_id" ]; then
            # On baseline x86_64 (SSE2+SSSE3, no AVX), avoid emitting xgetbv
            sed 's/__asm__ __volatile__(".byte 0x0f, 0x01, 0xd0" : "=a"(xcr0) : "c"(0) : "edx");/xcr0 = 0;/' "$src" > "$bdir/cpu_id_noavx.cc"
            compile_src="$bdir/cpu_id_noavx.cc"
        fi
        local obj="$bdir/obj/${base}.o"
        objs+=("$obj")
        /usr/bin/clang++ $extra_flags -I"$LIBYUV_SRC/include" -c "$compile_src" -o "$obj" &
        pids+=($!)
        if [ "${#pids[@]}" -ge "$max_jobs" ]; then
            wait "${pids[0]}"
            pids=("${pids[@]:1}")
        fi
    done
    for pid in "${pids[@]}"; do
        wait "$pid"
    done

    rm -f "$out_dir/lib/libyuv.a"
    /usr/bin/libtool -static -o "$out_dir/lib/libyuv.a" "${objs[@]}" 2>/dev/null || \
        /usr/bin/ar rcs "$out_dir/lib/libyuv.a" "${objs[@]}"

    cp -f "$LIBYUV_SRC/include/libyuv.h" "$out_dir/include/libyuv.h"
    cp -f "$LIBYUV_SRC"/include/libyuv/*.h "$out_dir/include/libyuv/"
    cp -f "$LIBYUV_SRC/LICENSE" "$out_dir/LICENSE" 2>/dev/null || true

    verify_static_arch "$out_dir/lib/libyuv.a" "$clang_arch"

    if [ "$arch" = "amd64" ]; then
        if objdump -d "${objs[@]}" 2>/dev/null | grep -qE '\t(v[a-z0-9]+|f16c|xgetbv|vzeroupper)\b|%ymm|%zmm'; then
            echo "FAIL: AVX/AVX2/FMA/F16C/xgetbv instruction detected in amd64 libyuv.a!" >&2
            objdump -d "${objs[@]}" | grep -E '\t(v[a-z0-9]+|f16c|xgetbv|vzeroupper)\b|%ymm|%zmm' | head -n 20 >&2
            exit 1
        fi
        echo "  OK  amd64 libyuv.a verified: 0 AVX/AVX2/FMA/F16C/xgetbv instructions"
    fi
}

fetch_sources
if [ "$ARCH_MODE" = "both" ] || [ "$ARCH_MODE" = "arm64" ]; then
    build_arch arm64
fi
if [ "$ARCH_MODE" = "both" ] || [ "$ARCH_MODE" = "amd64" ]; then
    build_arch amd64
fi

echo "PASS: build-vimage-deps.sh (${ARCH_MODE}) completed."
