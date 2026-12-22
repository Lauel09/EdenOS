#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
# build-litehtml.sh -- Reproducible out-of-tree dual-arch (arm64 + amd64)
# builder for upstream litehtml v0.10 (BSD-3-Clause) + bundled gumbo-parser (Apache-2.0).
#
# Output layout:
#   ../build/upstream-src/litehtml   (cached upstream source)
#   ../build/litehtml-arm64          (arm64 static libs + headers)
#   ../build/litehtml-amd64          (x86_64 static libs + headers)
#
# Usage: tools/build-litehtml.sh [--arch arm64|amd64|both] [--clean]
set -euo pipefail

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

CMAKE_BIN="${CMAKE_BIN:-$(command -v cmake 2>/dev/null || true)}"
NINJA_BIN="${NINJA_BIN:-$(command -v ninja 2>/dev/null || true)}"

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd -P)
BUILD_ROOT=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
UPSTREAM_DIR="$BUILD_ROOT/upstream-src"
LITEHTML_SRC="$UPSTREAM_DIR/litehtml"
HOST_SDK=${HOST_SDK:-$(xcrun --show-sdk-path)}
JOBS=${JOBS:-$(sysctl -n hw.ncpu 2>/dev/null || echo 8)}

LITEHTML_REPO="https://github.com/litehtml/litehtml.git"
LITEHTML_TAG="v0.10"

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

fetch_source() {
    mkdir -p "$UPSTREAM_DIR"
    if [ ! -f "$LITEHTML_SRC/CMakeLists.txt" ] || [ ! -f "$LITEHTML_SRC/src/gumbo/CMakeLists.txt" ]; then
        echo "[fetch] Cloning upstream litehtml ${LITEHTML_TAG} (BSD-3-Clause) + bundled gumbo-parser (Apache-2.0)..."
        rm -rf "$LITEHTML_SRC"
        git clone --depth 1 --branch "$LITEHTML_TAG" "$LITEHTML_REPO" "$LITEHTML_SRC"
    else
        echo "[fetch] Using cached upstream litehtml at $LITEHTML_SRC"
    fi
}

verify_static_arch() {
    local lib="$1"
    local want="$2"
    local got
    got=$(lipo -archs "$lib" 2>/dev/null || true)
    if [ "$got" != "$want" ]; then
        echo "FAIL: $lib lipo -archs='$got' expected='$want'" >&2
        exit 1
    fi
    printf "  OK  %-55s arch=%s\n" "${lib#$BUILD_ROOT/}" "$got"
}

build_arch() {
    local arch="$1"
    local clang_arch="$arch"
    local min_ver="11.0"
    local extra_flags=""
    if [ "$arch" = "amd64" ]; then
        clang_arch="x86_64"
        min_ver="10.15"
        extra_flags="-mno-avx -mno-avx2"
    fi

    local prefix="$BUILD_ROOT/litehtml-$arch"
    local work="$prefix/build"

    if [ "$CLEAN_BUILD" -eq 1 ]; then
        rm -rf "$prefix"
    fi

    if [ -f "$prefix/lib/liblitehtml.a" ] && [ -f "$prefix/lib/libgumbo.a" ] && \
       [ -f "$prefix/include/litehtml/litehtml.h" ]; then
        local cur_lh cur_gb
        cur_lh=$(lipo -archs "$prefix/lib/liblitehtml.a" 2>/dev/null || true)
        cur_gb=$(lipo -archs "$prefix/lib/libgumbo.a" 2>/dev/null || true)
        if [ "$cur_lh" = "$clang_arch" ] && [ "$cur_gb" = "$clang_arch" ]; then
            echo "[litehtml-$arch] Using existing liblitehtml.a + libgumbo.a ($cur_lh)"
            return 0
        fi
    fi

    echo "=== Building upstream litehtml ${LITEHTML_TAG} + gumbo-parser for $arch ($clang_arch) ==="
    rm -rf "$work"
    mkdir -p "$work" "$prefix/lib" "$prefix/include"

    local c_flags="-arch $clang_arch -mmacosx-version-min=$min_ver -O2 -fPIC -fno-common $extra_flags"
    local cxx_flags="-arch $clang_arch -mmacosx-version-min=$min_ver -O2 -fPIC -fno-common -std=c++17 $extra_flags"

    [ -n "$CMAKE_BIN" ] && [ -x "$CMAKE_BIN" ] || { echo "FAIL: cmake not found in PATH" >&2; exit 1; }
    [ -n "$NINJA_BIN" ] && [ -x "$NINJA_BIN" ] || { echo "FAIL: ninja not found in PATH" >&2; exit 1; }

    "$CMAKE_BIN" -S "$LITEHTML_SRC" -B "$work" \
        -G Ninja \
        -DCMAKE_MAKE_PROGRAM="$NINJA_BIN" \
        -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_SYSTEM_NAME=Darwin \
        -DCMAKE_OSX_ARCHITECTURES="$clang_arch" \
        -DCMAKE_OSX_DEPLOYMENT_TARGET="$min_ver" \
        -DCMAKE_OSX_SYSROOT="$HOST_SDK" \
        -DCMAKE_C_COMPILER=/usr/bin/clang \
        -DCMAKE_CXX_COMPILER=/usr/bin/clang++ \
        -DCMAKE_AR=/usr/bin/ar \
        -DCMAKE_RANLIB=/usr/bin/ranlib \
        -DCMAKE_C_FLAGS="$c_flags" \
        -DCMAKE_CXX_FLAGS="$cxx_flags" \
        -DCMAKE_INSTALL_PREFIX="$prefix" \
        -DBUILD_SHARED_LIBS=OFF \
        -DLITEHTML_BUILD_TESTING=OFF \
        -DEXTERNAL_GUMBO=OFF

    "$CMAKE_BIN" --build "$work" -j"$JOBS"
    "$CMAKE_BIN" --install "$work"

    # Ensure gumbo headers are installed alongside litehtml headers
    mkdir -p "$prefix/include/gumbo"
    cp -f "$LITEHTML_SRC/src/gumbo/include"/*.h "$prefix/include/gumbo/" 2>/dev/null || true

    verify_static_arch "$prefix/lib/liblitehtml.a" "$clang_arch"
    verify_static_arch "$prefix/lib/libgumbo.a" "$clang_arch"
}

fetch_source

if [ "$ARCH_MODE" = "arm64" ] || [ "$ARCH_MODE" = "both" ]; then
    build_arch arm64
fi
if [ "$ARCH_MODE" = "amd64" ] || [ "$ARCH_MODE" = "both" ]; then
    build_arch amd64
fi

echo "=== build-litehtml.sh DONE (arch=$ARCH_MODE) ==="
