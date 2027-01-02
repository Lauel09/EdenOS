#!/bin/bash
# Build and stage shared ggml (libggml-base.dylib, libggml.dylib, and dynamic CPU/BLAS/Vulkan backends)
# into EdenOS sysroots (arm64 and/or amd64).
#
# Usage:
#   tools/build-ggml.sh [--arch arm64|amd64|both] [--clean]
set -euo pipefail
. "$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)/lib/toolchain-env.sh"

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
EDEN_ROOT="$(cd "$SCRIPT_DIR/.." && pwd)"
BUILD_ROOT="$(cd "$EDEN_ROOT/.." && pwd)/build"
GGML_SRC="$EDEN_ROOT/Libraries/ggml/upstream"
GLSLC_SHIM="$EDEN_ROOT/Libraries/ggml/tools/glslc-shim.sh"
TC="$BUILD_ROOT/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain"
SWIFTSHADER_INC="$BUILD_ROOT/third_party/SwiftShader/include"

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
CCACHE_BIN="${CCACHE_BIN:-$(command -v ccache 2>/dev/null || true)}"

SPIRV_PREFIX="${SPIRV_HEADERS_PREFIX:-$BREW_PREFIX}"
if [ -z "$SPIRV_PREFIX" ] || [ ! -d "$SPIRV_PREFIX/include/spirv" ]; then
    for _cand in "$BREW_PREFIX" /usr/local /usr; do
        if [ -n "$_cand" ] && [ -d "$_cand/include/spirv" ]; then
            SPIRV_PREFIX="$_cand"
            break
        fi
    done
fi
SPIRV_INC="${SPIRV_INC:-${SPIRV_PREFIX:+$SPIRV_PREFIX/include/spirv}}"
SPIRV_CMAKE="${SPIRV_CMAKE:-${SPIRV_PREFIX:+$SPIRV_PREFIX/share/cmake/SPIRV-Headers}}"

ARCH_ARG="both"
DO_CLEAN=0
SYSROOT_OVERRIDE=""

while [ $# -gt 0 ]; do
    case "$1" in
        --arch)
            shift
            ARCH_ARG="${1:-both}"
            ;;
        --clean)
            DO_CLEAN=1
            ;;
        --sysroot)
            shift
            SYSROOT_OVERRIDE="${1:-}"
            ;;
        -h|--help)
            echo "Usage: $0 [--arch arm64|amd64|both] [--clean] [--sysroot PATH]"
            exit 0
            ;;
        *)
            echo "Unknown argument: $1" >&2
            exit 1
            ;;
    esac
    shift
done

export CCACHE_DIR="$BUILD_ROOT/ccache"
mkdir -p "$CCACHE_DIR"

if [ -z "$CMAKE_BIN" ] || [ ! -x "$CMAKE_BIN" ]; then
    echo "ERROR: cmake not found in PATH" >&2
    exit 1
fi
if [ -z "$NINJA_BIN" ] || [ ! -x "$NINJA_BIN" ]; then
    echo "ERROR: ninja not found in PATH" >&2
    exit 1
fi
if [ -z "$SPIRV_INC" ] || [ ! -d "$SPIRV_INC" ] || [ -z "$SPIRV_CMAKE" ] || [ ! -d "$SPIRV_CMAKE" ]; then
    echo "ERROR: SPIRV-Headers not found (set SPIRV_HEADERS_PREFIX or install spirv-headers)" >&2
    exit 1
fi
if [ ! -d "$GGML_SRC" ]; then
    echo "ERROR: vendored ggml source not found at $GGML_SRC" >&2
    exit 1
fi
if [ ! -x "$GLSLC_SHIM" ]; then
    chmod +x "$GLSLC_SHIM"
fi

HOST_SDK="${HOST_SDK:-$(eden_find_sdk)}"
HOST_JOBS="$(sysctl -n hw.ncpu 2>/dev/null || echo 8)"

prepare_stage_inc() {
    local arch="$1"
    local sysroot="$2"
    local stage_inc="$3"

    rm -rf "$stage_inc"
    mkdir -p "$stage_inc/include/vulkan" "$stage_inc/include/spirv" "$stage_inc/share/cmake/SPIRV-Headers"

    # Base Vulkan C headers from EdenOS sysroot
    cp -R "$sysroot/usr/include/vulkan/"* "$stage_inc/include/vulkan/"
    if [ -d "$sysroot/usr/include/vk_video" ]; then
        mkdir -p "$stage_inc/include/vk_video"
        cp -R "$sysroot/usr/include/vk_video/"* "$stage_inc/include/vk_video/"
    fi

    # Header-only Vulkan-Hpp C++ bindings (and matching vulkan_core.h) from SwiftShader third_party
    # Zero runtime linkage — target links strictly against <sysroot>/usr/lib/libvulkan.1.dylib.
    if [ -d "$SWIFTSHADER_INC/vulkan" ]; then
        cp -f "$SWIFTSHADER_INC/vulkan/"*.hpp "$stage_inc/include/vulkan/" 2>/dev/null || true
        cp -f "$SWIFTSHADER_INC/vulkan/vulkan_core.h" "$stage_inc/include/vulkan/vulkan_core.h"
        cp -f "$SWIFTSHADER_INC/vulkan/vulkan.h" "$stage_inc/include/vulkan/vulkan.h"
        cp -f "$SWIFTSHADER_INC/vulkan/vk_platform.h" "$stage_inc/include/vulkan/vk_platform.h"
    fi
    if [ -d "$SWIFTSHADER_INC/vk_video" ]; then
        mkdir -p "$stage_inc/include/vk_video"
        cp -R "$SWIFTSHADER_INC/vk_video/"* "$stage_inc/include/vk_video/"
    fi

    # Header-only MIT SPIRV-Headers staged locally so CMake FIND_ROOT_PATH_MODE_* stays ONLY
    cp -R "$SPIRV_INC/"* "$stage_inc/include/spirv/"
    cp -R "$SPIRV_CMAKE/"* "$stage_inc/share/cmake/SPIRV-Headers/"
    # Patch staged SPIRV-HeadersTargets.cmake if it hardcodes a host prefix
    if [ -f "$stage_inc/share/cmake/SPIRV-Headers/SPIRV-HeadersTargets.cmake" ]; then
        python3 - "$stage_inc/share/cmake/SPIRV-Headers/SPIRV-HeadersTargets.cmake" "${SPIRV_PREFIX:+$SPIRV_PREFIX/include}" "$stage_inc/include" <<'PY'
import sys
path, old_inc, new_inc = sys.argv[1], sys.argv[2], sys.argv[3]
s = open(path, encoding="utf-8").read()
if old_inc and old_inc in s:
    s = s.replace(old_inc, new_inc)
open(path, "w", encoding="utf-8").write(s)
PY
    fi
}

resolve_path() {
    python3 -c 'import os, sys; print(os.path.realpath(sys.argv[1]))' "$1"
}

fix_install_names_and_rpath() {
    local dylib="$1"
    local id_path="$2"

    install_name_tool -id "$id_path" "$dylib"

    # Rewrite any libggml-base / libggml / @rpath / absolute build-tree refs to canonical EdenOS paths
    local dep
    otool -L "$dylib" | tail -n +2 | awk '{print $1}' | while IFS= read -r dep; do
        [ -z "$dep" ] && continue
        case "$dep" in
            *libggml-base*.dylib)
                install_name_tool -change "$dep" "/usr/lib/libggml-base.dylib" "$dylib"
                ;;
            *libggml.dylib|*libggml.[0-9]*.dylib)
                install_name_tool -change "$dep" "/usr/lib/libggml.dylib" "$dylib"
                ;;
            *libvulkan*.dylib)
                install_name_tool -change "$dep" "/usr/lib/libvulkan.1.dylib" "$dylib"
                ;;
            *libBLAS*.dylib)
                install_name_tool -change "$dep" "/System/Library/Frameworks/Accelerate.framework/Versions/A/Frameworks/vecLib.framework/Versions/A/libBLAS.dylib" "$dylib"
                ;;
        esac
    done

    # Strip any LC_RPATH entries
    local rpath
    otool -l "$dylib" | awk '/cmd LC_RPATH/{flag=1;next} flag && /path /{print $2; flag=0}' | while IFS= read -r rpath; do
        [ -z "$rpath" ] && continue
        install_name_tool -delete_rpath "$rpath" "$dylib" 2>/dev/null || true
    done
}

audit_sysroot_arch() {
    local arch="$1"
    local expected_lipo="$2"
    local sysroot="$3"

    echo "=== Auditing staged ggml binaries for $arch ($sysroot) ==="
    local files=(
        "$sysroot/usr/lib/libggml-base.dylib"
        "$sysroot/usr/lib/libggml.dylib"
        "$sysroot/usr/lib/ggml/libggml-cpu.dylib"
        "$sysroot/usr/lib/ggml/libggml-blas.dylib"
        "$sysroot/usr/lib/ggml/libggml-vulkan.dylib"
    )
    local expected_ids=(
        "/usr/lib/libggml-base.dylib"
        "/usr/lib/libggml.dylib"
        "/usr/lib/ggml/libggml-cpu.dylib"
        "/usr/lib/ggml/libggml-blas.dylib"
        "/usr/lib/ggml/libggml-vulkan.dylib"
    )

    local i f eid got_arch got_id deps
    for i in "${!files[@]}"; do
        f="${files[$i]}"
        eid="${expected_ids[$i]}"
        if [ ! -f "$f" ]; then
            echo "FAIL: missing staged dylib: $f" >&2
            exit 1
        fi
        got_arch="$(lipo -archs "$f")"
        if [ "$got_arch" != "$expected_lipo" ]; then
            echo "FAIL: $f arch mismatch: got '$got_arch', expected '$expected_lipo'" >&2
            exit 1
        fi
        got_id="$(otool -D "$f" | tail -n 1)"
        if [ "$got_id" != "$eid" ]; then
            echo "FAIL: $f install_name mismatch: got '$got_id', expected '$eid'" >&2
            exit 1
        fi
        deps="$(otool -L "$f" | tail -n +2)"
        echo "  [OK] $(basename "$f"): arch=$got_arch id=$got_id"
        echo "$deps" | sed 's/^/       /'
        if echo "$deps" | grep -Eq '(/opt/homebrew|/usr/local|/Users/|@rpath|^[^/]*[[:space:]]/Library/)'; then
            echo "FAIL: host/Homebrew/rpath leak detected in $f!" >&2
            exit 1
        fi
    done

    if [ "$arch" = "amd64" ]; then
        echo "=== Checking amd64 AVX/AVX2/AVX512/FMA instruction absence ==="
        local objdump_bin="$TC/usr/bin/llvm-objdump"
        [ -x "$objdump_bin" ] || objdump_bin="$(command -v llvm-objdump 2>/dev/null || true)"
        [ -x "$objdump_bin" ] || [ -z "$BREW_PREFIX" ] || [ ! -x "$BREW_PREFIX/opt/llvm/bin/llvm-objdump" ] || objdump_bin="$BREW_PREFIX/opt/llvm/bin/llvm-objdump"
        [ -x "$objdump_bin" ] || objdump_bin="$(command -v objdump 2>/dev/null || echo /usr/bin/objdump)"
        for f in "${files[@]}"; do
            local avx_count
            avx_count="$("$objdump_bin" -d "$f" | grep -Eic '(%ymm|%zmm|\bv(add|sub|mul|div|fmadd|fmsub|fnmadd|fnmsub|mova|movu|movd|movq|broadcast|zeroupper|insert|extract|perm|shuf|cvt|pxor|por|pand|padd|pmul|dp|sqrt|max|min|cmp|blend|gather|maskmov))' || true)"
            echo "  [AVX check] $(basename "$f"): $avx_count AVX/AVX2/FMA instructions"
            if [ "$avx_count" -ne 0 ]; then
                echo "FAIL: found $avx_count AVX/AVX2/FMA instructions in amd64 $f!" >&2
                "$objdump_bin" -d "$f" | grep -Ei '(%ymm|%zmm|\bv(add|sub|mul|div|fmadd|fmsub|fnmadd|fnmsub|mova|movu|movd|movq|broadcast|zeroupper|insert|extract|perm|shuf|cvt|pxor|por|pand|padd|pmul|dp|sqrt|max|min|cmp|blend|gather|maskmov))' | head -n 20 >&2
                exit 1
            fi
        done
    fi
}

build_arch() {
    local arch="$1"
    local sysroot sdk triple cmake_proc osx_arch lipo_arch
    local cpu_flags cmake_cpu_args

    sysroot="${SYSROOT_OVERRIDE:-$BUILD_ROOT/sysroot-$arch}"
    if [ "$arch" = "arm64" ]; then
        sdk="$( (CDPATH= cd -P -- "$BUILD_ROOT/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-arm64.sdk/usr/include" 2>/dev/null && cd ../.. && pwd -P) || echo "$BUILD_ROOT/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk")"
        triple="arm64-apple-darwin21"
        cmake_proc="arm64"
        osx_arch="arm64"
        lipo_arch="arm64"
        cpu_flags="-march=armv8.2-a+fp16+dotprod"
        cmake_cpu_args=(
            -DGGML_NATIVE=OFF
            -DGGML_CPU_ARM_ARCH=armv8.2-a+fp16+dotprod
        )
    elif [ "$arch" = "amd64" ]; then
        sdk="$BUILD_ROOT/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-amd64.sdk"
        triple="x86_64-apple-darwin21"
        cmake_proc="x86_64"
        osx_arch="x86_64"
        lipo_arch="x86_64"
        cpu_flags="-march=penryn -mno-sse4.2 -mno-popcnt -mno-avx -mno-avx2 -mno-fma -mno-f16c -mno-avx512f -mno-bmi2"
        cmake_cpu_args=(
            -DGGML_NATIVE=OFF
            -DGGML_SSE42=OFF
            -DGGML_AVX=OFF
            -DGGML_AVX2=OFF
            -DGGML_AVX512=OFF
            -DGGML_AVX512_VBMI=OFF
            -DGGML_AVX512_VNNI=OFF
            -DGGML_AVX512_BF16=OFF
            -DGGML_AVX_VNNI=OFF
            -DGGML_F16C=OFF
            -DGGML_FMA=OFF
            -DGGML_BMI2=OFF
            -DGGML_LLAMAFILE=OFF
        )
    else
        echo "ERROR: unsupported arch '$arch'" >&2
        exit 1
    fi

    if [ "$arch" = "amd64" ]; then
        if [ -L "$sdk" ] || [ ! -d "$sdk/usr/include" ]; then
            echo "ERROR: amd64 SDK missing or symlinked at $sdk (refusing to fall back to arm64)" >&2
            exit 1
        fi
    fi

    local build_dir="$BUILD_ROOT/ggml-build-$arch"
    local stage_dir="$build_dir/stage"
    local stage_inc="$BUILD_ROOT/ggml-build-inc-$arch"

    if [ "$DO_CLEAN" -eq 1 ]; then
        rm -rf "$build_dir" "$stage_inc"
    fi
    mkdir -p "$build_dir"

    echo "============================================================"
    echo "Building ggml v1.2.0 for EdenOS $arch"
    echo "  sysroot: $sysroot"
    echo "  sdk:     $sdk"
    echo "  build:   $build_dir"
    echo "============================================================"

    prepare_stage_inc "$arch" "$sysroot" "$stage_inc"

    local blas_lib="$sysroot/System/Library/Frameworks/Accelerate.framework/Versions/A/Frameworks/vecLib.framework/Versions/A/libBLAS.dylib"
    local vk_lib="$sysroot/usr/lib/libvulkan.1.dylib"
    if [ ! -f "$blas_lib" ]; then
        echo "ERROR: sysroot libBLAS.dylib not found: $blas_lib" >&2
        exit 1
    fi
    if [ ! -f "$vk_lib" ]; then
        echo "ERROR: sysroot libvulkan.1.dylib not found: $vk_lib" >&2
        exit 1
    fi

    # Host toolchain for vulkan-shaders-gen (compiled & run on macOS host at build time)
    cat > "$build_dir/host-toolchain.cmake" <<EOF
set(CMAKE_C_COMPILER "/usr/bin/clang")
set(CMAKE_CXX_COMPILER "/usr/bin/clang++")
set(CMAKE_OSX_SYSROOT "$HOST_SDK")
EOF
    if [ -n "$CCACHE_BIN" ]; then
        cat >> "$build_dir/host-toolchain.cmake" <<EOF
set(CMAKE_C_COMPILER_LAUNCHER "$CCACHE_BIN")
set(CMAKE_CXX_COMPILER_LAUNCHER "$CCACHE_BIN")
EOF
    fi

    # Target cross-compilation toolchain for EdenOS
    local common_cflags="-target $triple --sysroot=$sdk -isysroot $sdk -Wno-incompatible-sysroot -isystem $sysroot/usr/include -F$sysroot/System/Library/Frameworks -F$sysroot/System/Library/Frameworks/Accelerate.framework/Versions/A/Frameworks $cpu_flags"
    local common_ldflags="-target $triple --sysroot=$sdk -isysroot $sdk -L$sysroot/usr/lib -F$sysroot/System/Library/Frameworks -F$sysroot/System/Library/Frameworks/Accelerate.framework/Versions/A/Frameworks -Wl,-syslibroot,$sdk -Wl,-L$sysroot/usr/lib -Wl,-search_paths_first -lc++ -lc++abi"

    cat > "$build_dir/edenos-toolchain.cmake" <<EOF
set(CMAKE_SYSTEM_NAME Darwin)
set(CMAKE_SYSTEM_PROCESSOR "$cmake_proc")
set(CMAKE_CROSSCOMPILING TRUE)
set(CMAKE_OSX_ARCHITECTURES "$osx_arch" CACHE STRING "" FORCE)
set(CMAKE_OSX_SYSROOT "$sdk" CACHE PATH "" FORCE)
set(CMAKE_SYSROOT "$sdk")

set(CMAKE_C_COMPILER "$TC/usr/bin/clang")
set(CMAKE_CXX_COMPILER "$TC/usr/bin/clang++")
set(CMAKE_AR "$TC/usr/bin/ar" CACHE FILEPATH "" FORCE)
set(CMAKE_RANLIB "$TC/usr/bin/ranlib" CACHE FILEPATH "" FORCE)
set(CMAKE_LINKER "$TC/usr/bin/ld64" CACHE FILEPATH "" FORCE)
EOF
    if [ -n "$CCACHE_BIN" ]; then
        cat >> "$build_dir/edenos-toolchain.cmake" <<EOF
set(CMAKE_C_COMPILER_LAUNCHER "$CCACHE_BIN")
set(CMAKE_CXX_COMPILER_LAUNCHER "$CCACHE_BIN")
EOF
    fi
    cat >> "$build_dir/edenos-toolchain.cmake" <<EOF

set(CMAKE_FIND_ROOT_PATH "$sysroot;$sdk;$stage_inc")
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)

set(CMAKE_C_FLAGS_INIT "$common_cflags")
set(CMAKE_CXX_FLAGS_INIT "$common_cflags")
set(CMAKE_SHARED_LINKER_FLAGS_INIT "$common_ldflags")
set(CMAKE_MODULE_LINKER_FLAGS_INIT "$common_ldflags")
set(CMAKE_EXE_LINKER_FLAGS_INIT "$common_ldflags")
EOF

    "$CMAKE_BIN" -S "$GGML_SRC" -B "$build_dir" -G Ninja \
        -DCMAKE_MAKE_PROGRAM="$NINJA_BIN" \
        -DCMAKE_TOOLCHAIN_FILE="$build_dir/edenos-toolchain.cmake" \
        -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_INSTALL_PREFIX=/usr \
        -DCMAKE_INSTALL_LIBDIR=lib \
        -DCMAKE_INSTALL_INCLUDEDIR=include \
        -DCMAKE_INSTALL_NAME_DIR=/usr/lib \
        -DCMAKE_BUILD_WITH_INSTALL_RPATH=OFF \
        -DCMAKE_SKIP_RPATH=ON \
        -DCMAKE_MACOSX_RPATH=OFF \
        -DBUILD_SHARED_LIBS=ON \
        -DGGML_BACKEND_DL=ON \
        -DGGML_BACKEND_DIR=/usr/lib/ggml \
        -DGGML_CPU=ON \
        -DGGML_ACCELERATE=OFF \
        -DGGML_BLAS=ON \
        -DGGML_BLAS_VENDOR=Apple \
        -DBLAS_FOUND=TRUE \
        -DBLAS_LIBRARIES="$blas_lib" \
        -DGGML_VULKAN=ON \
        -DVulkan_INCLUDE_DIR="$stage_inc/include" \
        -DVulkan_LIBRARY="$vk_lib" \
        -DVulkan_GLSLC_EXECUTABLE="$GLSLC_SHIM" \
        -DSPIRV-Headers_DIR="$stage_inc/share/cmake/SPIRV-Headers" \
        -DGGML_VULKAN_SPIRV_INCLUDE_DIR="$stage_inc/include" \
        -DGGML_VULKAN_SHADERS_GEN_TOOLCHAIN="$build_dir/host-toolchain.cmake" \
        -DGGML_METAL=OFF \
        -DGGML_OPENMP=OFF \
        -DGGML_CCACHE=OFF \
        -DGGML_BUILD_TESTS=OFF \
        -DGGML_BUILD_EXAMPLES=OFF \
        "${cmake_cpu_args[@]}"

    "$CMAKE_BIN" --build "$build_dir" -j "$HOST_JOBS"

    rm -rf "$stage_dir"
    DESTDIR="$stage_dir" "$CMAKE_BIN" --install "$build_dir"

    # Stage into EdenOS sysroot cleanly
    mkdir -p "$sysroot/usr/lib/ggml" "$sysroot/usr/include" "$sysroot/usr/lib/cmake/ggml" "$sysroot/usr/lib/pkgconfig"

    # Resolve real binaries (not symlinks) for libggml-base and libggml so canonical .dylib paths are real files
    local base_real ggml_real
    base_real="$(resolve_path "$stage_dir/usr/lib/libggml-base.dylib")"
    ggml_real="$(resolve_path "$stage_dir/usr/lib/libggml.dylib")"

    rm -f "$sysroot/usr/lib/libggml-base"*.dylib "$sysroot/usr/lib/libggml."*.dylib "$sysroot/usr/lib/libggml.dylib"
    cp -f "$base_real" "$sysroot/usr/lib/libggml-base.dylib"
    cp -f "$ggml_real" "$sysroot/usr/lib/libggml.dylib"

    # Stage dynamic backend plugins in single canonical /usr/lib/ggml/ directory
    rm -f "$sysroot/usr/lib/ggml/libggml-"*.dylib
    for plugin in libggml-cpu.dylib libggml-blas.dylib libggml-vulkan.dylib; do
        local p_src=""
        if [ -f "$stage_dir/usr/lib/ggml/$plugin" ]; then
            p_src="$(resolve_path "$stage_dir/usr/lib/ggml/$plugin")"
        elif [ -f "$build_dir/bin/$plugin" ]; then
            p_src="$(resolve_path "$build_dir/bin/$plugin")"
        fi
        if [ -z "$p_src" ] || [ ! -f "$p_src" ]; then
            echo "ERROR: built plugin $plugin not found in $stage_dir/usr/lib/ggml or $build_dir/bin" >&2
            exit 1
        fi
        cp -f "$p_src" "$sysroot/usr/lib/ggml/$plugin"
    done

    # Normalize install_names and strip rpaths
    fix_install_names_and_rpath "$sysroot/usr/lib/libggml-base.dylib" "/usr/lib/libggml-base.dylib"
    fix_install_names_and_rpath "$sysroot/usr/lib/libggml.dylib" "/usr/lib/libggml.dylib"
    fix_install_names_and_rpath "$sysroot/usr/lib/ggml/libggml-cpu.dylib" "/usr/lib/ggml/libggml-cpu.dylib"
    fix_install_names_and_rpath "$sysroot/usr/lib/ggml/libggml-blas.dylib" "/usr/lib/ggml/libggml-blas.dylib"
    fix_install_names_and_rpath "$sysroot/usr/lib/ggml/libggml-vulkan.dylib" "/usr/lib/ggml/libggml-vulkan.dylib"

    # Public headers
    cp -f "$stage_dir/usr/include/"ggml*.h "$sysroot/usr/include/"
    cp -f "$stage_dir/usr/include/gguf.h" "$sysroot/usr/include/"

    # CMake package exports (ggml-targets.cmake + ggml-config.cmake + ggml-config-version.cmake)
    cat > "$sysroot/usr/lib/cmake/ggml/ggml-targets.cmake" <<'EOF'
if(CMAKE_VERSION VERSION_LESS 3.16)
    message(FATAL_ERROR "ggml requires CMake 3.16 or newer")
endif()

get_filename_component(_GGML_IMPORT_PREFIX "${CMAKE_CURRENT_LIST_FILE}" PATH)
get_filename_component(_GGML_IMPORT_PREFIX "${_GGML_IMPORT_PREFIX}" PATH)
get_filename_component(_GGML_IMPORT_PREFIX "${_GGML_IMPORT_PREFIX}" PATH)
get_filename_component(_GGML_IMPORT_PREFIX "${_GGML_IMPORT_PREFIX}" PATH)
if(_GGML_IMPORT_PREFIX STREQUAL "/")
    set(_GGML_IMPORT_PREFIX "")
endif()

if(NOT TARGET ggml::ggml-base)
    add_library(ggml::ggml-base SHARED IMPORTED)
    set_target_properties(ggml::ggml-base PROPERTIES
        INTERFACE_COMPILE_DEFINITIONS "GGML_SHARED;GGML_BACKEND_DL"
        INTERFACE_INCLUDE_DIRECTORIES "${_GGML_IMPORT_PREFIX}/include"
        IMPORTED_LOCATION "${_GGML_IMPORT_PREFIX}/lib/libggml-base.dylib"
        IMPORTED_SONAME "/usr/lib/libggml-base.dylib"
    )
endif()

if(NOT TARGET ggml::ggml)
    add_library(ggml::ggml SHARED IMPORTED)
    set_target_properties(ggml::ggml PROPERTIES
        INTERFACE_COMPILE_DEFINITIONS "GGML_SHARED;GGML_BACKEND_DL;GGML_BACKEND_DIR=\"/usr/lib/ggml\""
        INTERFACE_INCLUDE_DIRECTORIES "${_GGML_IMPORT_PREFIX}/include"
        INTERFACE_LINK_LIBRARIES "ggml::ggml-base"
        IMPORTED_LOCATION "${_GGML_IMPORT_PREFIX}/lib/libggml.dylib"
        IMPORTED_SONAME "/usr/lib/libggml.dylib"
    )
endif()

if(NOT TARGET ggml)
    add_library(ggml ALIAS ggml::ggml)
endif()
if(NOT TARGET ggml-base)
    add_library(ggml-base ALIAS ggml::ggml-base)
endif()

unset(_GGML_IMPORT_PREFIX)
EOF

    cat > "$sysroot/usr/lib/cmake/ggml/ggml-config.cmake" <<'EOF'
set(GGML_VERSION "1.2.0")
set(GGML_BUILD_COMMIT "4b326040f9303c302abf1ab9703261be2286b167")
set(GGML_SHARED_LIB ON)
set(GGML_BACKEND_DL ON)
set(GGML_BACKEND_DIR "/usr/lib/ggml")
set(GGML_AVAILABLE_BACKENDS "ggml-cpu;ggml-blas;ggml-vulkan")

include("${CMAKE_CURRENT_LIST_DIR}/ggml-targets.cmake")

get_filename_component(_GGML_PREFIX "${CMAKE_CURRENT_LIST_DIR}/../../.." ABSOLUTE)
set(GGML_INCLUDE_DIR "${_GGML_PREFIX}/include")
set(GGML_LIB_DIR "${_GGML_PREFIX}/lib")
set(GGML_LIBRARIES ggml::ggml ggml::ggml-base)
unset(_GGML_PREFIX)

set(ggml_FOUND TRUE)
EOF

    cat > "$sysroot/usr/lib/cmake/ggml/ggml-config-version.cmake" <<'EOF'
set(PACKAGE_VERSION "1.2.0")
if(PACKAGE_FIND_VERSION)
    if(PACKAGE_VERSION VERSION_LESS PACKAGE_FIND_VERSION)
        set(PACKAGE_VERSION_COMPATIBLE FALSE)
    else()
        set(PACKAGE_VERSION_COMPATIBLE TRUE)
        if(PACKAGE_FIND_VERSION STREQUAL PACKAGE_VERSION)
            set(PACKAGE_VERSION_EXACT TRUE)
        endif()
    endif()
else()
    set(PACKAGE_VERSION_COMPATIBLE TRUE)
endif()
EOF

    # pkg-config file
    cat > "$sysroot/usr/lib/pkgconfig/ggml.pc" <<'EOF'
prefix=/usr
exec_prefix=${prefix}
libdir=${exec_prefix}/lib
includedir=${prefix}/include

Name: ggml
Description: Tensor library for machine learning (EdenOS shared build with dynamic CPU/BLAS/Vulkan backends)
Version: 1.2.0
Libs: -L${libdir} -lggml -lggml-base
Cflags: -I${includedir} -DGGML_SHARED -DGGML_BACKEND_DL
EOF

    audit_sysroot_arch "$arch" "$lipo_arch" "$sysroot"
}

case "$ARCH_ARG" in
    arm64)
        build_arch arm64
        ;;
    amd64)
        build_arch amd64
        ;;
    both)
        build_arch arm64
        build_arch amd64
        ;;
    *)
        echo "ERROR: invalid --arch '$ARCH_ARG' (expected arm64, amd64, or both)" >&2
        exit 1
        ;;
esac

echo "=== build-ggml.sh ($ARCH_ARG) COMPLETE ==="
