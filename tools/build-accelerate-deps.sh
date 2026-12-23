#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
# build-accelerate-deps.sh -- Reproducible out-of-tree dual-arch (arm64 + amd64)
# builder for upstream SLEEF (BSL-1.0) and header-only Eigen 3.4.0 (MPL-2.0).
#
# Output layout:
#   ../build/upstream-src/sleef
#   ../build/upstream-src/eigen
#   ../build/third_party/accelerate-deps-{arm64,amd64}/
#     lib/libsleef.a
#     include/sleef.h
#     include/eigen3/Eigen/...
#
# Usage: tools/build-accelerate-deps.sh [--arch arm64|amd64|both] [--clean]
set -euo pipefail
. "$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)/lib/toolchain-env.sh"

BREW_PREFIX=""
if command -v brew >/dev/null 2>&1; then
    BREW_PREFIX="$(brew --prefix 2>/dev/null || true)"
elif [ -x /opt/homebrew/bin/brew ]; then # probe
    BREW_PREFIX="$(/opt/homebrew/bin/brew --prefix 2>/dev/null || true)"
elif [ -x /usr/local/bin/brew ]; then # probe
    BREW_PREFIX="$(/usr/local/bin/brew --prefix 2>/dev/null || true)"
fi
export PATH="${BREW_PREFIX:+$BREW_PREFIX/bin:}/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin"
_HOST_ARCH="$(uname -m)"

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd -P)
BUILD_ROOT=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
UPSTREAM_DIR="$BUILD_ROOT/upstream-src"
SLEEF_SRC="$UPSTREAM_DIR/sleef"
EIGEN_SRC="$UPSTREAM_DIR/eigen"
HOST_SDK=${HOST_SDK:-$(eden_find_sdk)}

SLEEF_REPO="https://github.com/shibatch/sleef.git"
SLEEF_TAG="3.8"
EIGEN_REPO="https://gitlab.com/libeigen/eigen.git"
EIGEN_TAG="3.4.0"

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
    if [ ! -f "$SLEEF_SRC/CMakeLists.txt" ]; then
        echo "[fetch] Cloning upstream SLEEF ${SLEEF_TAG} (BSL-1.0)..."
        rm -rf "$SLEEF_SRC"
        git clone --depth 1 --branch "$SLEEF_TAG" "$SLEEF_REPO" "$SLEEF_SRC"
    else
        echo "[fetch] Using cached upstream SLEEF at $SLEEF_SRC"
    fi
    if [ ! -f "$EIGEN_SRC/Eigen/Dense" ]; then
        echo "[fetch] Cloning upstream Eigen ${EIGEN_TAG} (MPL-2.0)..."
        rm -rf "$EIGEN_SRC"
        git clone --depth 1 --branch "$EIGEN_TAG" "$EIGEN_REPO" "$EIGEN_SRC"
    else
        echo "[fetch] Using cached upstream Eigen at $EIGEN_SRC"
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

stage_eigen() {
    local out_dir="$1"
    mkdir -p "$out_dir/include/eigen3"
    rm -rf "$out_dir/include/eigen3/Eigen"
    cp -R "$EIGEN_SRC/Eigen" "$out_dir/include/eigen3/Eigen"
    cp -f "$EIGEN_SRC/COPYING.MPL2" "$out_dir/include/eigen3/COPYING.MPL2" 2>/dev/null || true
    printf "  OK  %-55s (Eigen %s, MPL-2.0)\n" "${out_dir#$BUILD_ROOT/}/include/eigen3" "$EIGEN_TAG"
}

ensure_sleef_native_tools() {
    local native_build="$BUILD_ROOT/third_party/sleef-native-tools"
    if [ "$CLEAN_BUILD" -eq 1 ]; then
        rm -rf "$native_build"
    fi
    if [ ! -x "$native_build/bin/mkrename" ]; then
        echo "[build] Building SLEEF native host codegen tools..."
        mkdir -p "$native_build"
        cmake -S "$SLEEF_SRC" -B "$native_build" -G Ninja \
            -DCMAKE_BUILD_TYPE=Release \
            -DCMAKE_C_COMPILER=/usr/bin/clang \
            -DCMAKE_OSX_SYSROOT="$HOST_SDK" \
            -DBUILD_SHARED_LIBS=OFF \
            -DSLEEF_BUILD_DFT=OFF \
            -DSLEEF_BUILD_TESTS=OFF \
            -DSLEEF_BUILD_QUAD=OFF \
            -DSLEEF_BUILD_GNUABI_LIBS=OFF \
            -DSLEEF_BUILD_SCALAR_LIB=OFF \
            -DSLEEF_ENABLE_LLVM_BITCODE=OFF \
            -DSLEEF_DISABLE_OPENMP=ON \
            -DSLEEF_DISABLE_MPFR=ON \
            -DSLEEF_DISABLE_FFTW=ON \
            -DSLEEF_DISABLE_SSL=ON
        cmake --build "$native_build" --target mkrename mkdisp mkalias mkmasked_gnuabi 2>/dev/null || \
        cmake --build "$native_build" --target mkrename mkdisp mkalias
    else
        echo "[reuse] Using cached SLEEF native tools at $native_build"
    fi
}

build_arch() {
    local arch="$1"
    local clang_arch cmake_proc extra_cflags
    local out_dir="$BUILD_ROOT/third_party/accelerate-deps-${arch}"
    local bdir="$BUILD_ROOT/third_party/sleef-build-${arch}"

    if [ "$CLEAN_BUILD" -eq 1 ]; then
        rm -rf "$out_dir" "$bdir"
    fi
    mkdir -p "$out_dir/lib" "$out_dir/include" "$bdir"

    local -a arch_cmake_args=()
    if [ "$arch" = "arm64" ]; then
        clang_arch="arm64"
        cmake_proc="arm64"
        extra_cflags="-arch arm64 -isysroot ${HOST_SDK} -mmacosx-version-min=11.0 -O2 -fPIC -fvisibility=hidden"
        arch_cmake_args+=(
            -DSLEEF_DISABLE_SVE=ON
            -DSLEEF_ENABLE_ADVSIMD=ON
        )
    else
        clang_arch="x86_64"
        cmake_proc="x86_64"
        extra_cflags="-arch x86_64 -isysroot ${HOST_SDK} -mmacosx-version-min=11.0 -O2 -fPIC -fvisibility=hidden -msse2 -mno-avx -mno-avx2 -mno-fma -mno-f16c"
        arch_cmake_args+=(
            -DSLEEF_DISABLE_SSE4=ON
            -DSLEEF_DISABLE_AVX=ON
            -DSLEEF_DISABLE_AVX2=ON
            -DSLEEF_DISABLE_AVX512F=ON
            -DSLEEF_DISABLE_FMA4=ON
            -DSLEEF_ENFORCE_SSE2=ON
        )
    fi

    echo "[build] SLEEF ${SLEEF_TAG} (${arch} / ${clang_arch})..."
    local native_build="$BUILD_ROOT/third_party/sleef-native-tools"
    local -a cross_args=()
    if [ "$_HOST_ARCH" != "$cmake_proc" ]; then
        cross_args+=(
            -DCMAKE_SYSTEM_NAME=Darwin
            -DCMAKE_SYSTEM_PROCESSOR="$cmake_proc"
            -DNATIVE_BUILD_DIR="$native_build"
        )
    fi

    cmake -S "$SLEEF_SRC" -B "$bdir" -G Ninja \
        -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_C_COMPILER=/usr/bin/clang \
        -DCMAKE_OSX_ARCHITECTURES="$clang_arch" \
        -DCMAKE_OSX_SYSROOT="$HOST_SDK" \
        -DCMAKE_OSX_DEPLOYMENT_TARGET=11.0 \
        -DCMAKE_C_FLAGS="$extra_cflags" \
        -DCMAKE_C_VISIBILITY_PRESET=hidden \
        -DCMAKE_POSITION_INDEPENDENT_CODE=ON \
        -DBUILD_SHARED_LIBS=OFF \
        -DSLEEF_BUILD_DFT=OFF \
        -DSLEEF_BUILD_TESTS=OFF \
        -DSLEEF_BUILD_QUAD=OFF \
        -DSLEEF_BUILD_GNUABI_LIBS=OFF \
        -DSLEEF_BUILD_SCALAR_LIB=OFF \
        -DSLEEF_ENABLE_LLVM_BITCODE=OFF \
        -DSLEEF_DISABLE_OPENMP=ON \
        -DSLEEF_DISABLE_MPFR=ON \
        -DSLEEF_DISABLE_FFTW=ON \
        -DSLEEF_DISABLE_SSL=ON \
        -DSLEEF_SHOW_CONFIG=1 \
        ${cross_args[@]+"${cross_args[@]}"} \
        ${arch_cmake_args[@]+"${arch_cmake_args[@]}"}

    cmake --build "$bdir" --target sleef

    cp -f "$bdir/lib/libsleef.a" "$out_dir/lib/libsleef.a"
    cp -f "$bdir/include/sleef.h" "$out_dir/include/sleef.h"
    verify_static_arch "$out_dir/lib/libsleef.a" "$clang_arch"

    if [ "$arch" = "amd64" ]; then
        # Verify zero AVX/AVX2/FMA instructions in amd64 libsleef.a
        if otool -tV "$out_dir/lib/libsleef.a" 2>/dev/null | grep -qE '%ymm|%zmm|\bv(add|sub|mul|div|fmadd|fmsub|mov|xor|and|or|broadcast|perm|pshuf)'; then
            echo "FAIL: AVX/AVX2/FMA instruction detected in amd64 libsleef.a!" >&2
            otool -tV "$out_dir/lib/libsleef.a" | grep -E '%ymm|%zmm|\bv(add|sub|mul|div|fmadd|fmsub|mov|xor|and|or|broadcast|perm|pshuf)' | head -n 20 >&2
            exit 1
        fi
        echo "  OK  amd64 libsleef.a verified: 0 AVX/AVX2/FMA instructions"
    fi

    stage_eigen "$out_dir"
}

fetch_sources
if [ "$ARCH_MODE" = "both" ] || [ "$ARCH_MODE" = "amd64" ]; then
    if [ "$_HOST_ARCH" != "x86_64" ]; then
        ensure_sleef_native_tools
    fi
fi
if [ "$ARCH_MODE" = "both" ] || [ "$ARCH_MODE" = "arm64" ]; then
    build_arch arm64
fi
if [ "$ARCH_MODE" = "both" ] || [ "$ARCH_MODE" = "amd64" ]; then
    build_arch amd64
fi

echo "PASS: build-accelerate-deps.sh (${ARCH_MODE}) completed."
