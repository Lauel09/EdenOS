#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
# Build and stage upstream llama.cpp (/usr/lib/libllama.dylib + /usr/include/llama.h)
# dynamically linked against EdenOS's shared /usr/lib/libggml.dylib + /usr/lib/libggml-base.dylib
# with ZERO duplicate vendored ggml build.
#
# Usage:
#   tools/build-llama.sh [--arch arm64|amd64|both] [--clean] [--from-source]
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
EDEN_ROOT="$(cd "$SCRIPT_DIR/.." && pwd)"
BUILD_ROOT="${BUILD_ROOT:-$(cd "$EDEN_ROOT/.." && pwd)/build}"
. "$EDEN_ROOT/tools/lib/toolchain-env.sh"
. "$EDEN_ROOT/tools/lib/prebuilt-cache.sh"

LLAMA_REPO="${LLAMA_REPO:-https://github.com/ggml-org/llama.cpp.git}"
LLAMA_TAG="${LLAMA_TAG:-v1.1.1}"
LLAMA_SRC="${LLAMA_SRC:-$BUILD_ROOT/upstream-src/llama.cpp}"
CMAKE_BIN="${CMAKE_BIN:-$(command -v cmake || true)}"
NINJA_BIN="${NINJA_BIN:-$(command -v ninja || true)}"

[ -n "$CMAKE_BIN" ] || { echo "ERROR: cmake not found in PATH" >&2; exit 1; }
[ -n "$NINJA_BIN" ] || { echo "ERROR: ninja not found in PATH" >&2; exit 1; }

ARCH_ARG="both"
DO_CLEAN=0
SYSROOT_OVERRIDE=""

while [ $# -gt 0 ]; do
    case "$1" in
        --arch)
            shift
            ARCH_ARG="${1:-both}"
            ;;
        --arch=*)
            ARCH_ARG="${1#--arch=}"
            ;;
        --clean)
            DO_CLEAN=1
            EDEN_PREBUILT_FROM_SOURCE=1
            ;;
        --from-source)
            EDEN_PREBUILT_FROM_SOURCE=1
            ;;
        --sysroot)
            shift
            SYSROOT_OVERRIDE="${1:-}"
            ;;
        -h|--help)
            echo "Usage: $0 [--arch arm64|amd64|both] [--clean] [--from-source] [--sysroot PATH]"
            exit 0
            ;;
        *)
            echo "Unknown argument: $1" >&2
            exit 1
            ;;
    esac
    shift
done

case "$ARCH_ARG" in
    arm64|amd64) ARCHES="$ARCH_ARG" ;;
    both) ARCHES="arm64 amd64" ;;
    *) echo "ERROR: invalid --arch '$ARCH_ARG' (expected arm64, amd64, or both)" >&2; exit 1 ;;
esac

HOST_JOBS="$(eden_host_nproc)"

fetch_llama_src() {
    if [ ! -d "$LLAMA_SRC" ] || [ ! -f "$LLAMA_SRC/CMakeLists.txt" ]; then
        echo "[fetch] Cloning upstream llama.cpp ($LLAMA_TAG) into $LLAMA_SRC..."
        mkdir -p "$(dirname "$LLAMA_SRC")"
        git clone --depth 1 --branch "$LLAMA_TAG" "$LLAMA_REPO" "$LLAMA_SRC"
    fi
}

fix_install_names_and_rpath() {
    local dylib="$1"
    local id_path="$2"

    "$EDEN_INSTALL_NAME_TOOL" -id "$id_path" "$dylib"

    local dep
    "$EDEN_OTOOL" -L "$dylib" | tail -n +2 | awk '{print $1}' | while IFS= read -r dep; do
        [ -z "$dep" ] && continue
        case "$dep" in
            *libggml-base*.dylib)
                "$EDEN_INSTALL_NAME_TOOL" -change "$dep" "/usr/lib/libggml-base.dylib" "$dylib"
                ;;
            *libggml.dylib|*libggml.[0-9]*.dylib)
                "$EDEN_INSTALL_NAME_TOOL" -change "$dep" "/usr/lib/libggml.dylib" "$dylib"
                ;;
            *libllama*.dylib)
                "$EDEN_INSTALL_NAME_TOOL" -change "$dep" "/usr/lib/libllama.dylib" "$dylib"
                ;;
        esac
    done

    local rpath
    "$EDEN_OTOOL" -l "$dylib" | awk '/cmd LC_RPATH/{flag=1;next} flag && /path /{print $2; flag=0}' | while IFS= read -r rpath; do
        [ -z "$rpath" ] && continue
        "$EDEN_INSTALL_NAME_TOOL" -delete_rpath "$rpath" "$dylib" 2>/dev/null || true
    done
}

audit_sysroot_arch() {
    local arch="$1"
    local expected_lipo="$2"
    local sysroot="$3"
    local f="$sysroot/usr/lib/libllama.dylib"
    local eid="/usr/lib/libllama.dylib"

    echo "=== Auditing staged libllama.dylib for $arch ($sysroot) ==="
    if [ ! -f "$f" ]; then
        echo "FAIL: missing staged dylib: $f" >&2
        exit 1
    fi

    local got_arch got_id deps
    got_arch="$("$EDEN_LIPO" -archs "$f")"
    if [ "$got_arch" != "$expected_lipo" ]; then
        echo "FAIL: $f arch mismatch: got '$got_arch', expected '$expected_lipo'" >&2
        exit 1
    fi

    got_id="$("$EDEN_OTOOL" -D "$f" | tail -n 1 | tr -d ' \r')"
    if [ "$got_id" != "$eid" ]; then
        echo "FAIL: $f install_name mismatch: got '$got_id', expected '$eid'" >&2
        exit 1
    fi

    deps="$("$EDEN_OTOOL" -L "$f" | tail -n +2)"
    echo "  [OK] libllama.dylib: arch=$got_arch id=$got_id"
    echo "$deps" | sed 's/^/       /'

    if echo "$deps" | grep -Eq '(/opt/homebrew|/usr/local|/Users/|@rpath|[[:space:]]/Library/)'; then
        echo "FAIL: host/Homebrew/@rpath leak detected in $f!" >&2
        exit 1
    fi

    if ! echo "$deps" | grep -q '/usr/lib/libggml.dylib'; then
        echo "FAIL: $f does not link /usr/lib/libggml.dylib!" >&2
        exit 1
    fi
    if ! echo "$deps" | grep -q '/usr/lib/libggml-base.dylib'; then
        echo "FAIL: $f does not link /usr/lib/libggml-base.dylib!" >&2
        exit 1
    fi

    # Verify ZERO duplicate _ggml_* symbols exported by libllama.dylib
    local dup_ggml
    dup_ggml="$("$EDEN_NM" -gU "$f" | awk '{print $3}' | grep -E '^_ggml_' || true)"
    local dup_count=0
    if [ -n "$dup_ggml" ]; then
        dup_count="$(printf '%s\n' "$dup_ggml" | wc -l | tr -d ' ')"
    fi
    echo "  [OK] duplicate exported _ggml_* symbols in libllama.dylib: $dup_count"
    if [ "$dup_count" -ne 0 ]; then
        echo "FAIL: libllama.dylib exports $dup_count duplicate _ggml_* symbols!" >&2
        printf '%s\n' "$dup_ggml" | head -n 20 >&2
        exit 1
    fi

    if [ "$arch" = "amd64" ]; then
        local objdump_bin
        objdump_bin="$(eden_find_tool llvm-objdump || eden_find_tool objdump || true)"
        [ -n "$objdump_bin" ] || { echo "FAIL: llvm-objdump/objdump not found" >&2; exit 1; }
        local avx_count
        avx_count="$("$objdump_bin" -d "$f" | grep -Eic '(%ymm|%zmm|\bv(add|sub|mul|div|fmadd|fmsub|fnmadd|fnmsub|mova|movu|movd|movq|broadcast|zeroupper|insert|extract|perm|shuf|cvt|pxor|por|pand|padd|pmul|dp|sqrt|max|min|cmp|blend|gather|maskmov))' || true)"
        echo "  [AVX check] libllama.dylib: $avx_count AVX/AVX2/FMA/F16C instructions"
        if [ "$avx_count" -ne 0 ]; then
            echo "FAIL: found $avx_count AVX/AVX2/FMA instructions in amd64 $f!" >&2
            exit 1
        fi
    fi
}

build_arch() {
    local arch="$1"
    unset EDEN_SYSROOT EDEN_SDKROOT
    eden_toolchain_init "$arch"
    [ -x "$EDEN_CC" ] || { echo "ERROR: EdenOS toolchain clang not found at $EDEN_CC" >&2; exit 1; }

    local sysroot="${SYSROOT_OVERRIDE:-$EDEN_SYSROOT}" sdk="$EDEN_SDKROOT"
    local cmake_proc="$EDEN_CLANG_ARCH" osx_arch="$EDEN_CLANG_ARCH" lipo_arch="$EDEN_CLANG_ARCH"
    local triple cpu_flags

    if [ "$arch" = "arm64" ]; then
        triple="arm64-apple-darwin21"
        cpu_flags="-march=armv8.2-a+fp16+dotprod"
    elif [ "$arch" = "amd64" ]; then
        triple="x86_64-apple-darwin21"
        cpu_flags="-march=penryn -mno-sse4.2 -mno-popcnt -mno-avx -mno-avx2 -mno-fma -mno-f16c -mno-avx512f -mno-bmi2"
    else
        echo "ERROR: unsupported arch '$arch'" >&2
        exit 1
    fi

    if [ ! -f "$sysroot/usr/lib/libggml.dylib" ] || [ ! -f "$sysroot/usr/lib/libggml-base.dylib" ]; then
        echo "ERROR: staged ggml libraries not found in $sysroot/usr/lib; run tools/build-ggml.sh first" >&2
        exit 1
    fi

    local build_dir="$BUILD_ROOT/third_party/llama-$arch"
    local stage_dir="$build_dir/stage"
    local ggml_cmake_dir="$build_dir/ggml-cmake"

    if [ "$DO_CLEAN" -eq 1 ]; then
        rm -rf "$build_dir"
    fi
    mkdir -p "$build_dir" "$ggml_cmake_dir"

    echo "============================================================"
    echo "Building upstream llama.cpp for EdenOS $arch (shared system ggml)"
    echo "  src:     $LLAMA_SRC"
    echo "  sysroot: $sysroot"
    echo "  sdk:     $sdk"
    echo "  build:   $build_dir"
    echo "============================================================"

    # Provide a clean ggml-config.cmake shim pointing to sysroot libggml + libggml-base
    # without pre-creating the 'ggml' alias (llama.cpp CMakeLists creates 'ggml' ALIAS 'ggml::ggml').
    cat > "$ggml_cmake_dir/ggml-config.cmake" <<EOF
if(NOT TARGET ggml::ggml-base)
    add_library(ggml::ggml-base SHARED IMPORTED)
    set_target_properties(ggml::ggml-base PROPERTIES
        INTERFACE_COMPILE_DEFINITIONS "GGML_SHARED;GGML_BACKEND_DL"
        INTERFACE_INCLUDE_DIRECTORIES "$sysroot/usr/include"
        IMPORTED_LOCATION "$sysroot/usr/lib/libggml-base.dylib"
        IMPORTED_SONAME "/usr/lib/libggml-base.dylib"
    )
endif()
if(NOT TARGET ggml::ggml)
    add_library(ggml::ggml SHARED IMPORTED)
    set_target_properties(ggml::ggml PROPERTIES
        INTERFACE_COMPILE_DEFINITIONS "GGML_SHARED;GGML_BACKEND_DL;GGML_BACKEND_DIR=\"/usr/lib/ggml\""
        INTERFACE_INCLUDE_DIRECTORIES "$sysroot/usr/include"
        INTERFACE_LINK_LIBRARIES "ggml::ggml-base"
        IMPORTED_LOCATION "$sysroot/usr/lib/libggml.dylib"
        IMPORTED_SONAME "/usr/lib/libggml.dylib"
    )
endif()
set(ggml_FOUND TRUE)
EOF

    local common_cflags="-target $triple --sysroot=$sdk -isysroot $sdk -Wno-incompatible-sysroot -isystem $sysroot/usr/include $cpu_flags"
    local common_ldflags="-target $triple --sysroot=$sdk -isysroot $sdk -L$sysroot/usr/lib -Wl,-syslibroot,$sdk -Wl,-L$sysroot/usr/lib -Wl,-search_paths_first -lc++ -lc++abi"

    cat > "$build_dir/edenos-toolchain.cmake" <<EOF
set(CMAKE_SYSTEM_NAME Darwin)
set(CMAKE_SYSTEM_PROCESSOR "$cmake_proc")
set(CMAKE_CROSSCOMPILING TRUE)
set(CMAKE_OSX_ARCHITECTURES "$osx_arch" CACHE STRING "" FORCE)
set(CMAKE_OSX_SYSROOT "$sdk" CACHE PATH "" FORCE)
set(CMAKE_SYSROOT "$sdk")

set(CMAKE_C_COMPILER "$EDEN_CC")
set(CMAKE_CXX_COMPILER "$EDEN_CXX")
set(CMAKE_AR "$EDEN_AR" CACHE FILEPATH "" FORCE)
set(CMAKE_RANLIB "$EDEN_RANLIB" CACHE FILEPATH "" FORCE)
set(CMAKE_LINKER "$EDEN_LD" CACHE FILEPATH "" FORCE)

set(CMAKE_C_COMPILER_LAUNCHER "$EDEN_CCACHE")
set(CMAKE_CXX_COMPILER_LAUNCHER "$EDEN_CCACHE")

set(CMAKE_FIND_ROOT_PATH "$sysroot;$sdk;$ggml_cmake_dir")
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

    "$CMAKE_BIN" -S "$LLAMA_SRC" -B "$build_dir" -G Ninja \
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
        -DLLAMA_USE_SYSTEM_GGML=ON \
        -Dggml_DIR="$ggml_cmake_dir" \
        -DLLAMA_BUILD_COMMON=OFF \
        -DLLAMA_BUILD_TESTS=OFF \
        -DLLAMA_BUILD_TOOLS=OFF \
        -DLLAMA_BUILD_EXAMPLES=OFF \
        -DLLAMA_BUILD_SERVER=OFF \
        -DLLAMA_BUILD_APP=OFF \
        -DLLAMA_OPENSSL=OFF \
        -DLLAMA_CURL=OFF \
        -DLLAMA_ALL_WARNINGS=OFF

    "$CMAKE_BIN" --build "$build_dir" --target llama -j "$HOST_JOBS"

    local built_lib=""
    for cand in "$build_dir/bin/libllama.dylib" "$build_dir/src/libllama.dylib"; do
        if [ -e "$cand" ]; then
            built_lib="$(python3 -c 'import os, sys; print(os.path.realpath(sys.argv[1]))' "$cand")"
            break
        fi
    done
    if [ -z "$built_lib" ] || [ ! -f "$built_lib" ]; then
        echo "ERROR: built libllama.dylib not found in $build_dir" >&2
        exit 1
    fi

    mkdir -p "$sysroot/usr/lib" "$sysroot/usr/include" "$sysroot/usr/lib/pkgconfig"
    rm -f "$sysroot/usr/lib/libllama"*.dylib
    cp -f "$built_lib" "$sysroot/usr/lib/libllama.dylib"
    chmod 0755 "$sysroot/usr/lib/libllama.dylib"

    fix_install_names_and_rpath "$sysroot/usr/lib/libllama.dylib" "/usr/lib/libllama.dylib"

    cp -f "$LLAMA_SRC/include/llama.h" "$sysroot/usr/include/llama.h"
    if [ -f "$LLAMA_SRC/include/llama-cpp.h" ]; then
        cp -f "$LLAMA_SRC/include/llama-cpp.h" "$sysroot/usr/include/llama-cpp.h"
    fi

    cat > "$sysroot/usr/lib/pkgconfig/llama.pc" <<'EOF'
prefix=/usr
exec_prefix=${prefix}
libdir=${exec_prefix}/lib
includedir=${prefix}/include

Name: llama
Description: Upstream llama.cpp inference library linked against EdenOS shared libggml
Version: 1.2.0
Requires: ggml
Libs: -L${libdir} -lllama
Cflags: -I${includedir}
EOF

    audit_sysroot_arch "$arch" "$lipo_arch" "$sysroot"
}

if [ -n "$SYSROOT_OVERRIDE" ]; then
    # Private sysroot slot: build from source straight into the slot, never
    # touching the shared sysroot or the prebuilt cache (both are keyed to the
    # canonical sysroot path).
    fetch_llama_src
    for arch in $ARCHES; do
        build_arch "$arch"
    done
else
    RECIPE=$(prebuilt_recipe_hash "@$EDEN_ROOT/tools/build-llama.sh" "$LLAMA_TAG")
    pkg_name() { prebuilt_pkg_name llama "$LLAMA_TAG" "$1" "$RECIPE"; }

    prebuilt_restore_arches "$BUILD_ROOT" pkg_name $ARCHES
    if [ -n "$PREBUILT_TODO" ]; then
        fetch_llama_src
    fi
    for arch in $PREBUILT_TODO; do
        build_arch "$arch"
        pack_files=(
            "sysroot-$arch/usr/lib/libllama.dylib"
            "sysroot-$arch/usr/include/llama.h"
            "sysroot-$arch/usr/lib/pkgconfig/llama.pc"
        )
        if [ -f "$BUILD_ROOT/sysroot-$arch/usr/include/llama-cpp.h" ]; then
            pack_files+=("sysroot-$arch/usr/include/llama-cpp.h")
        fi
        prebuilt_pack_paths "$(pkg_name "$arch")" "$BUILD_ROOT" "${pack_files[@]}"
    done
fi

echo "=== build-llama.sh ($ARCH_ARG) COMPLETE ==="
