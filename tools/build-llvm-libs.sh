#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
# build-llvm-libs.sh -- Reproducible out-of-tree dual-arch (arm64 + amd64)
# builder for the in-tree LLVM/Clang/TAPI/LLD libraries at
# Developer/Default.xctoolchain/llvm/llvm.
#
# Output layout (relative to repo parent ../build):
#   ../build/llvm-arm64/
#   ../build/llvm-x86_64/
#
# Consumed by Libraries/VulkanMetal/Makefile (Indium/Iridium LLVM bitcode
# lowering) and tools/clt/gen-guest-sdk.py (in-tree tapi).
#
# Usage: tools/build-llvm-libs.sh [--arch arm64|amd64|both] [--clean] [--from-source]
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
EDEN_ROOT="$(cd "$SCRIPT_DIR/.." && pwd)"
BUILD_ROOT="${BUILD_ROOT:-$(cd "$EDEN_ROOT/.." && pwd)/build}"
LLVM_SRC="$EDEN_ROOT/Developer/Default.xctoolchain/llvm/llvm"
. "$EDEN_ROOT/tools/lib/prebuilt-cache.sh"

CMAKE_BIN="${CMAKE_BIN:-$(command -v cmake || true)}"
NINJA_BIN="${NINJA_BIN:-$(command -v ninja || true)}"
CCACHE_BIN="${CCACHE_BIN:-$(command -v ccache || true)}"

[ -d "$LLVM_SRC" ] || { echo "ERROR: in-tree LLVM source not found at $LLVM_SRC" >&2; exit 1; }
[ -n "$CMAKE_BIN" ] || { echo "ERROR: cmake not found in PATH" >&2; exit 1; }
[ -n "$NINJA_BIN" ] || { echo "ERROR: ninja not found in PATH" >&2; exit 1; }

ARCH_MODE="both"
DO_CLEAN=0

while [ $# -gt 0 ]; do
    case "$1" in
        --arch)
            shift
            ARCH_MODE="${1:-both}"
            ;;
        --arch=*)
            ARCH_MODE="${1#--arch=}"
            ;;
        --clean)
            DO_CLEAN=1
            EDEN_PREBUILT_FROM_SOURCE=1
            ;;
        --from-source)
            EDEN_PREBUILT_FROM_SOURCE=1
            ;;
        -h|--help)
            echo "Usage: $0 [--arch arm64|amd64|both] [--clean] [--from-source]"
            exit 0
            ;;
        *)
            echo "Unknown argument: $1" >&2
            exit 1
            ;;
    esac
    shift
done

case "$ARCH_MODE" in
    arm64|amd64) ARCHES="$ARCH_MODE" ;;
    both) ARCHES="arm64 amd64" ;;
    *) echo "ERROR: unsupported --arch '$ARCH_MODE' (expected arm64|amd64|both)" >&2; exit 2 ;;
esac

export CCACHE_DIR="${CCACHE_DIR:-$BUILD_ROOT/ccache}"
mkdir -p "$CCACHE_DIR"

HOST_JOBS="$(sysctl -n hw.ncpu 2>/dev/null || nproc 2>/dev/null || echo 8)"

build_arch() {
    local arch="$1"
    local osx_arch bdir
    if [ "$arch" = "arm64" ]; then
        osx_arch="arm64"
        bdir="$BUILD_ROOT/llvm-arm64"
    else
        osx_arch="x86_64"
        bdir="$BUILD_ROOT/llvm-x86_64"
    fi

    if [ "$DO_CLEAN" -eq 1 ]; then
        rm -rf "$bdir"
    fi
    mkdir -p "$bdir"

    local launcher_args=()
    if [ -n "$CCACHE_BIN" ]; then
        launcher_args=(-DCMAKE_C_COMPILER_LAUNCHER="$CCACHE_BIN" -DCMAKE_CXX_COMPILER_LAUNCHER="$CCACHE_BIN")
    fi

    echo "=== [$arch] Configuring in-tree LLVM (clang;tapi;lld) into $bdir ==="
    "$CMAKE_BIN" -S "$LLVM_SRC" -B "$bdir" -G Ninja \
        -DCMAKE_MAKE_PROGRAM="$NINJA_BIN" \
        -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_OSX_ARCHITECTURES="$osx_arch" \
        -DLLVM_ENABLE_PROJECTS="clang;tapi;lld" \
        -DLLVM_TARGETS_TO_BUILD="X86;AArch64" \
        -DLLVM_INCLUDE_TESTS=OFF \
        -DLLVM_INCLUDE_BENCHMARKS=OFF \
        -DLLVM_INCLUDE_EXAMPLES=OFF \
        -DLLVM_ENABLE_ZSTD=OFF \
        "${launcher_args[@]}"

    echo "=== [$arch] Building LLVM libraries and tools ==="
    "$CMAKE_BIN" --build "$bdir" -j "$HOST_JOBS"
}

LLVM_VER=$(sed -n 's/^ *set(LLVM_VERSION_[MP][A-Z]* \([0-9]*\)).*/\1/p' "$LLVM_SRC/CMakeLists.txt" | paste -sd. -)
RECIPE=$(prebuilt_recipe_hash "@$EDEN_ROOT/tools/build-llvm-libs.sh" "@$EDEN_ROOT/Developer/Default.xctoolchain/llvm")
pkg_name() { prebuilt_pkg_name llvm-libs "$LLVM_VER" "$1" "$RECIPE"; }

prebuilt_restore_arches "$BUILD_ROOT" pkg_name $ARCHES
for arch in $PREBUILT_TODO; do
    build_arch "$arch"
    out="llvm-${arch/amd64/x86_64}"
    prebuilt_pack_paths "$(pkg_name "$arch")" "$BUILD_ROOT" \
        "$out/bin/clang*" "$out/bin/ll*tblgen" "$out/bin/lld*" "$out/bin/ld*" "$out/bin/wasm-ld" \
        "$out/bin/tapi" "$out/bin/dsymutil" "$out/lib/*.a" "$out/lib/libtapi.dylib" "$out/lib/clang" "$out/include"
done
