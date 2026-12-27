#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
# build-swiftshader.sh -- Reproducible out-of-tree dual-arch (arm64 + amd64)
# builder for upstream Khronos glslang (BSD-3-Clause/Apache-2.0) and Google
# SwiftShader Vulkan 1.3 CPU ICD (Apache-2.0).
#
# Output layout (relative to repo parent ../build):
#   ../build/third_party/glslang
#   ../build/third_party/SwiftShader
#   ../build/vk-{arm64,x86_64}/install/lib/libglslang*.a
#   ../build/vk-{arm64,x86_64}/install/lib/libvk_swiftshader.dylib
#   ../build/sysroot-{arm64,amd64}/usr/lib/libvk_swiftshader.dylib
#
# Usage: tools/build-swiftshader.sh [--arch arm64|amd64|both] [--clean] [--from-source]
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
EDEN_ROOT="$(cd "$SCRIPT_DIR/.." && pwd)"
BUILD_ROOT="${BUILD_ROOT:-$(cd "$EDEN_ROOT/.." && pwd)/build}"
THIRD_PARTY="$BUILD_ROOT/third_party"
. "$EDEN_ROOT/tools/lib/toolchain-env.sh"
. "$EDEN_ROOT/tools/lib/prebuilt-cache.sh"

# Full hashes: servers refuse to fetch a commit by its short name.
GLSLANG_REPO="${GLSLANG_REPO:-https://github.com/KhronosGroup/glslang.git}"
GLSLANG_REV="${GLSLANG_REV:-3bd74a3775e0a65710cbc2d40e9e5e1fc9046342}"
GLSLANG_SRC="${GLSLANG_SRC:-$THIRD_PARTY/glslang}"

SWIFTSHADER_REPO="${SWIFTSHADER_REPO:-https://swiftshader.googlesource.com/SwiftShader}"
SWIFTSHADER_REV="${SWIFTSHADER_REV:-8c473a111d30c193683b93600b6f571940800d08}"
SWIFTSHADER_SRC="${SWIFTSHADER_SRC:-$THIRD_PARTY/SwiftShader}"
SWIFTSHADER_PATCH_DIR="$EDEN_ROOT/tools/patches/swiftshader"

CMAKE_BIN="${CMAKE_BIN:-$(command -v cmake || true)}"
NINJA_BIN="${NINJA_BIN:-$(command -v ninja || true)}"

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

mkdir -p "$THIRD_PARTY"

HOST_JOBS="$(eden_host_nproc)"

fetch_repo() {
    local name="$1" url="$2" rev="$3" dest="$4"
    # A restored prebuilt leaves headers here without a checkout.
    if [ ! -d "$dest/.git" ]; then
        echo "[fetch] Cloning $name ($rev) from $url..."
        rm -rf "$dest"
        git clone --depth 1 "$url" "$dest"
    fi
    case $(git -C "$dest" rev-parse HEAD) in
        "$rev"*)
            echo "[fetch] Using $name checkout at $dest"
            return 0
            ;;
    esac
    if ! git -C "$dest" checkout "$rev" 2>/dev/null; then
        git -C "$dest" fetch --depth 1 origin "$rev" && git -C "$dest" checkout FETCH_HEAD
    fi
}

apply_patches() {
    local dest="$1" patch
    for patch in "$SWIFTSHADER_PATCH_DIR"/*.patch; do
        if git -C "$dest" apply -R --check "$patch" 2>/dev/null; then
            continue # already applied
        fi
        echo "[patch] ${patch##*/}"
        git -C "$dest" apply "$patch" || { echo "ERROR: ${patch##*/} does not apply to $dest" >&2; exit 1; }
    done
}

build_arch() {
    local arch="$1"
    unset EDEN_SYSROOT EDEN_SDKROOT
    eden_toolchain_init "$arch"
    [ -x "$EDEN_CC" ] || { echo "ERROR: EdenOS toolchain clang not found at $EDEN_CC" >&2; exit 1; }

    local vk_arch="$EDEN_CLANG_ARCH" osx_arch="$EDEN_CLANG_ARCH" sysroot="$EDEN_SYSROOT"
    local triple sdk extra_cpu_flags
    if [ "$arch" = "arm64" ]; then
        triple="aarch64-apple-darwin19"
        sdk="${SDK_ARM64:-$EDEN_SDKROOT}"
        extra_cpu_flags=""
    else
        triple="x86_64-apple-darwin19"
        if [ -n "${SDK_AMD64:-}" ]; then
            sdk="$SDK_AMD64"
        elif [ -d "$EDEN_ROOT/out/amd64-sdk" ]; then
            sdk="$EDEN_ROOT/out/amd64-sdk"
        else
            sdk="$EDEN_SDKROOT"
        fi
        extra_cpu_flags="-mno-avx -mno-avx2 -mno-fma -mno-f16c"
    fi

    [ -d "$sdk" ] || { echo "ERROR: SDK not found at $sdk" >&2; exit 1; }

    local vk_root="$BUILD_ROOT/vk-$vk_arch"
    local glslang_build="$vk_root/glslang-build"
    local ss_build="$vk_root/swiftshader-build"
    local install_dir="$vk_root/install"

    if [ "$DO_CLEAN" -eq 1 ]; then
        rm -rf "$glslang_build" "$ss_build" "$install_dir"
    fi
    mkdir -p "$glslang_build" "$ss_build" "$install_dir/lib"

    local common_flags="--target=$triple -mmacos-version-min=10.15 -isysroot $sdk -Wno-incompatible-sysroot $extra_cpu_flags"
    local launcher_args=()
    if [ -n "$EDEN_CCACHE" ]; then
        launcher_args=(-DCMAKE_C_COMPILER_LAUNCHER="$EDEN_CCACHE" -DCMAKE_CXX_COMPILER_LAUNCHER="$EDEN_CCACHE")
    fi

    echo "=== [$arch] Building glslang ==="
    "$CMAKE_BIN" -S "$GLSLANG_SRC" -B "$glslang_build" -G Ninja \
        -DCMAKE_MAKE_PROGRAM="$NINJA_BIN" \
        -DCMAKE_SYSTEM_NAME=Darwin \
        -DCMAKE_SYSTEM_PROCESSOR="$osx_arch" \
        -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_C_COMPILER="$EDEN_CC" \
        -DCMAKE_CXX_COMPILER="$EDEN_CXX" \
        -DCMAKE_AR="$EDEN_AR" \
        -DCMAKE_RANLIB="$EDEN_RANLIB" \
        -DCMAKE_OSX_ARCHITECTURES="$osx_arch" \
        -DCMAKE_OSX_DEPLOYMENT_TARGET=10.15 \
        -DCMAKE_OSX_SYSROOT="$sdk" \
        -DCMAKE_C_FLAGS="$common_flags" \
        -DCMAKE_CXX_FLAGS="$common_flags" \
        -DCMAKE_INSTALL_PREFIX="$install_dir" \
        -DENABLE_SPIRV=ON \
        -DENABLE_EXCEPTIONS=OFF \
        -DENABLE_RTTI=OFF \
        -DENABLE_GLSLANG_BINARIES=OFF \
        -DENABLE_GLSLANG_JS=OFF \
        -DENABLE_HLSL=OFF \
        -DENABLE_OPT=OFF \
        -DENABLE_PCH=OFF \
        -DGLSLANG_ENABLE_INSTALL=ON \
        "${launcher_args[@]}"
    "$CMAKE_BIN" --build "$glslang_build" -j "$HOST_JOBS"
    "$CMAKE_BIN" --install "$glslang_build"

    echo "=== [$arch] Building SwiftShader ==="
    "$CMAKE_BIN" -S "$SWIFTSHADER_SRC" -B "$ss_build" -G Ninja \
        -DCMAKE_MAKE_PROGRAM="$NINJA_BIN" \
        -DCMAKE_SYSTEM_NAME=Darwin \
        -DCMAKE_SYSTEM_PROCESSOR="$osx_arch" \
        -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_C_COMPILER="$EDEN_CC" \
        -DCMAKE_CXX_COMPILER="$EDEN_CXX" \
        -DCMAKE_AR="$EDEN_AR" \
        -DCMAKE_RANLIB="$EDEN_RANLIB" \
        -DCMAKE_OSX_ARCHITECTURES="$osx_arch" \
        -DCMAKE_OSX_DEPLOYMENT_TARGET=10.15 \
        -DCMAKE_OSX_SYSROOT="$sdk" \
        -DCMAKE_C_FLAGS="$common_flags" \
        -DCMAKE_CXX_FLAGS="$common_flags" \
        -DREACTOR_BACKEND=LLVM \
        -DSWIFTSHADER_BUILD_TESTS=OFF \
        -DSWIFTSHADER_BUILD_BENCHMARKS=OFF \
        -DSWIFTSHADER_BUILD_PVR=OFF \
        -DSWIFTSHADER_BUILD_WSI_MACOS=OFF \
        -DSWIFTSHADER_ENABLE_ASTC=OFF \
        "${launcher_args[@]}"
    "$CMAKE_BIN" --build "$ss_build" --target vk_swiftshader -j "$HOST_JOBS"

    local dylib="$ss_build/Darwin/libvk_swiftshader.dylib"
    [ -f "$dylib" ] || { echo "ERROR: expected $dylib after SwiftShader build" >&2; exit 1; }

    cp -f "$dylib" "$install_dir/lib/libvk_swiftshader.dylib"
    "$EDEN_INSTALL_NAME_TOOL" -id /usr/lib/libvk_swiftshader.dylib "$install_dir/lib/libvk_swiftshader.dylib"
}

stage_sysroot() {
    local install_dir="$BUILD_ROOT/vk-${1/amd64/x86_64}/install" sysroot="$BUILD_ROOT/sysroot-$1"
    if [ -d "$sysroot/usr/lib" ]; then
        cp -f "$install_dir/lib/libvk_swiftshader.dylib" "$sysroot/usr/lib/libvk_swiftshader.dylib"
        echo "  staged $sysroot/usr/lib/libvk_swiftshader.dylib"
    fi
}

RECIPE=$(prebuilt_recipe_hash "@$EDEN_ROOT/tools/build-swiftshader.sh" "@$SWIFTSHADER_PATCH_DIR" "$GLSLANG_REV" "$SWIFTSHADER_REV")
pkg_name() { prebuilt_pkg_name swiftshader "${SWIFTSHADER_REV:0:7}" "$1" "$RECIPE"; }

prebuilt_restore_arches "$BUILD_ROOT" pkg_name $ARCHES
if [ -n "$PREBUILT_TODO" ]; then
    fetch_repo "glslang" "$GLSLANG_REPO" "$GLSLANG_REV" "$GLSLANG_SRC"
    fetch_repo "SwiftShader" "$SWIFTSHADER_REPO" "$SWIFTSHADER_REV" "$SWIFTSHADER_SRC"
    apply_patches "$SWIFTSHADER_SRC"
fi
for arch in $PREBUILT_TODO; do
    build_arch "$arch"
    # build-ggml.sh takes its Vulkan headers from the SwiftShader tree.
    prebuilt_pack_paths "$(pkg_name "$arch")" "$BUILD_ROOT" \
        "vk-${arch/amd64/x86_64}/install" "${SWIFTSHADER_SRC#"$BUILD_ROOT"/}/include"
done
for arch in $ARCHES; do
    stage_sysroot "$arch"
done
