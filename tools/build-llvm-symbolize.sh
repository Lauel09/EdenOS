#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# build-llvm-symbolize.sh -- Cross-build minimal in-tree LLVM static libraries
# needed by PrivateFrameworks/CoreSymbolication.framework (P8-OBS-2):
#   LLVMDemangle, LLVMSupport, LLVMBinaryFormat, LLVMTargetParser,
#   LLVMObject, LLVMDebugInfoDWARF, LLVMSymbolize
#   (plus their minimal transitive LLVM component dependencies).
#
# Output directories:
#   ../build/llvm-symbolize-arm64
#   ../build/llvm-symbolize-amd64
#
# Usage:
#   sh tools/build-llvm-symbolize.sh [--arch arm64|amd64|both] [--from-source]

set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd -P)
. "$ROOT/tools/lib/toolchain-env.sh"

BREW_PREFIX=""
if [ "$(eden_host_os)" = "Darwin" ]; then
    if command -v brew >/dev/null 2>&1; then
        BREW_PREFIX="$(brew --prefix 2>/dev/null || true)"
    elif [ -x /opt/homebrew/bin/brew ]; then # probe
        BREW_PREFIX="$(/opt/homebrew/bin/brew --prefix 2>/dev/null || true)"
    elif [ -x /usr/local/bin/brew ]; then # probe
        BREW_PREFIX="$(/usr/local/bin/brew --prefix 2>/dev/null || true)"
    fi
fi
export PATH="${BREW_PREFIX:+$BREW_PREFIX/bin:}/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin:$PATH"

ARCH_MODE="both"
while [ $# -gt 0 ]; do
    case "$1" in
        --arch)
            shift
            [ $# -gt 0 ] || { echo "FAIL: --arch requires arm64|amd64|both" >&2; exit 2; }
            ARCH_MODE="$1"
            ;;
        --arch=*)
            ARCH_MODE="${1#--arch=}"
            ;;
        --from-source)
            EDEN_PREBUILT_FROM_SOURCE=1
            ;;
        -h|--help)
            echo "Usage: $0 [--arch arm64|amd64|both] [--from-source]"
            exit 0
            ;;
        *)
            echo "FAIL: unknown argument: $1" >&2
            exit 2
            ;;
    esac
    shift
done

case "$ARCH_MODE" in
    arm64) ARCHES="arm64" ;;
    amd64) ARCHES="amd64" ;;
    both)  ARCHES="arm64 amd64" ;;
    *) echo "FAIL: invalid --arch '$ARCH_MODE' (expected arm64|amd64|both)" >&2; exit 2 ;;
esac

PARENT=$(CDPATH= cd -- "$ROOT/.." && pwd -P)
BUILD="${EDEN_BUILD_DIR:-$PARENT/build}"
LLVM_SRC="$ROOT/Developer/Default.xctoolchain/llvm/llvm"

BUILD_ROOT="$BUILD"
. "$ROOT/tools/lib/prebuilt-cache.sh"
LLVM_VER=$(sed -n 's/^ *set(LLVM_VERSION_[MP][A-Z]* \([0-9]*\)).*/\1/p' "$LLVM_SRC/CMakeLists.txt" | paste -sd. -)
RECIPE=$(prebuilt_recipe_hash "@$ROOT/tools/build-llvm-symbolize.sh" "@$ROOT/Developer/Default.xctoolchain/llvm")
pkg_name() { prebuilt_pkg_name llvm-symbolize "$LLVM_VER" "$1" "$RECIPE"; }

prebuilt_restore_arches "$BUILD" pkg_name $ARCHES
if [ -z "$PREBUILT_TODO" ]; then
    echo "BUILD-LLVM-SYMBOLIZE-ALL-PASS arches=$ARCHES"
    exit 0
fi

[ -d "$LLVM_SRC" ] || { echo "FAIL: missing in-tree LLVM at $LLVM_SRC" >&2; exit 1; }

CMAKE_BIN=$(command -v cmake)
NINJA_BIN=$(command -v ninja)
NCPU=$(eden_host_nproc)
HOST_CC=$(eden_find_host_clang)
HOST_CXX=$(eden_find_host_clangxx)

eden_toolchain_init arm64
[ -x "$EDEN_CXX" ] || { echo "FAIL: missing EdenOS toolchain clang++ at $EDEN_CXX" >&2; exit 1; }
CCACHE_BIN="$EDEN_CCACHE"
unset MACOSX_DEPLOYMENT_TARGET

# Locate or build a host llvm-tblgen so cross-compilation never runs target binaries.
HOST_ARCH=$(uname -m)
TBLGEN=""
for cand in \
    "$BUILD/llvm-$HOST_ARCH/bin/llvm-tblgen" \
    "$BUILD/llvm-arm64/bin/llvm-tblgen" \
    "$BUILD/llvm-symbolize-host-tblgen/bin/llvm-tblgen"
do
    if [ -x "$cand" ]; then
        if [ "$(eden_host_os)" = "Darwin" ]; then
            if "$EDEN_LIPO" -archs "$cand" 2>/dev/null | grep -qw "$HOST_ARCH"; then
                TBLGEN="$cand"
                break
            fi
        elif "$cand" --version >/dev/null 2>&1; then
            TBLGEN="$cand"
            break
        fi
    fi
done

if [ -z "$TBLGEN" ]; then
    echo "==> [build-llvm-symbolize] Building host llvm-tblgen ($HOST_ARCH)"
    TBLGEN_DIR="$BUILD/llvm-symbolize-host-tblgen"
    mkdir -p "$TBLGEN_DIR"
    "$CMAKE_BIN" -G Ninja -S "$LLVM_SRC" -B "$TBLGEN_DIR" -Wno-dev \
        -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_C_COMPILER="$HOST_CC" \
        -DCMAKE_CXX_COMPILER="$HOST_CXX" \
        ${CCACHE_BIN:+-DCMAKE_C_COMPILER_LAUNCHER="$CCACHE_BIN"} \
        ${CCACHE_BIN:+-DCMAKE_CXX_COMPILER_LAUNCHER="$CCACHE_BIN"} \
        -DLLVM_TARGETS_TO_BUILD="" \
        -DLLVM_ENABLE_ZLIB=OFF \
        -DLLVM_ENABLE_ZSTD=OFF \
        -DLLVM_ENABLE_LIBXML2=OFF \
        -DLLVM_ENABLE_TERMINFO=OFF \
        -DLLVM_ENABLE_CURL=OFF \
        -DLLVM_ENABLE_HTTPLIB=OFF \
        -DLLVM_INCLUDE_TESTS=OFF \
        -DLLVM_INCLUDE_BENCHMARKS=OFF \
        -DLLVM_INCLUDE_EXAMPLES=OFF \
        -DLLVM_INCLUDE_UTILS=OFF \
        -DLLVM_BUILD_TOOLS=OFF \
        -DLLVM_ENABLE_BINDINGS=OFF \
        -DLLVM_ENABLE_OCAMLDOC=OFF
    "$CMAKE_BIN" --build "$TBLGEN_DIR" -j"$NCPU" --target llvm-tblgen
    TBLGEN="$TBLGEN_DIR/bin/llvm-tblgen"
fi

echo "==> [build-llvm-symbolize] Using host llvm-tblgen: $TBLGEN"

build_arch() {
    _arch="$1"
    unset EDEN_SYSROOT EDEN_SDKROOT
    eden_toolchain_init "$_arch"
    _slice="$EDEN_CLANG_ARCH"
    _sysroot="$EDEN_SYSROOT"
    _sdk="$EDEN_SDKROOT"
    if [ "$_arch" = "arm64" ]; then
        _triple="aarch64-apple-darwin19"
        _extra_flags=""
    else
        _triple="x86_64-apple-darwin19"
        [ -d "$ROOT/out/amd64-sdk" ] && _sdk="$ROOT/out/amd64-sdk"
        _extra_flags="-mno-avx -mno-avx2 -mno-fma -mno-f16c"
    fi

    [ -d "$_sdk" ] || { echo "FAIL: missing SDK $_sdk" >&2; exit 1; }
    [ -d "$_sysroot" ] || { echo "FAIL: missing sysroot $_sysroot" >&2; exit 1; }

    _out="$BUILD/llvm-symbolize-$_arch"
    mkdir -p "$_out"

    _common_flags="--target=$_triple -mmacos-version-min=10.15 -fPIC -fvisibility=hidden $_extra_flags"
    _cxx_flags="$_common_flags -fvisibility-inlines-hidden"
    _ld_flags="--target=$_triple --ld-path=$EDEN_LD -L$_sdk/usr/lib -L$_sysroot/usr/lib"

    echo "==> [build-llvm-symbolize][$_arch] Configuring in $_out"
    "$CMAKE_BIN" -G Ninja -S "$LLVM_SRC" -B "$_out" -Wno-dev \
        -DCMAKE_SYSTEM_NAME=Darwin \
        -DCMAKE_SYSTEM_PROCESSOR="$_slice" \
        -DCMAKE_OSX_ARCHITECTURES="$_slice" \
        -DCMAKE_OSX_SYSROOT="$_sdk" \
        -DCMAKE_OSX_DEPLOYMENT_TARGET="10.15" \
        -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_C_COMPILER="$EDEN_CC" \
        -DCMAKE_CXX_COMPILER="$EDEN_CXX" \
        -DCMAKE_AR="$EDEN_AR" \
        -DCMAKE_RANLIB="$EDEN_RANLIB" \
        -DCMAKE_NM="$EDEN_NM" \
        -DCMAKE_STRIP="$EDEN_STRIP" \
        ${EDEN_CCACHE:+-DCMAKE_C_COMPILER_LAUNCHER="$EDEN_CCACHE"} \
        ${EDEN_CCACHE:+-DCMAKE_CXX_COMPILER_LAUNCHER="$EDEN_CCACHE"} \
        -DCMAKE_C_FLAGS="$_common_flags" \
        -DCMAKE_CXX_FLAGS="$_cxx_flags" \
        -DCMAKE_EXE_LINKER_FLAGS="$_ld_flags" \
        -DCMAKE_SHARED_LINKER_FLAGS="$_ld_flags" \
        -DCMAKE_FIND_USE_CMAKE_SYSTEM_PATH=FALSE \
        -DCMAKE_IGNORE_PREFIX_PATH="/opt/homebrew;/usr/local" \
        -DLLVM_TABLEGEN="$TBLGEN" \
        -DLLVM_HOST_TRIPLE="$_triple" \
        -DLLVM_DEFAULT_TARGET_TRIPLE="$_triple" \
        -DLLVM_TARGETS_TO_BUILD="" \
        -DLLVM_ENABLE_PROJECTS="" \
        -DLLVM_ENABLE_ZLIB=OFF \
        -DLLVM_ENABLE_ZSTD=OFF \
        -DLLVM_ENABLE_LIBXML2=OFF \
        -DLLVM_ENABLE_TERMINFO=OFF \
        -DLLVM_ENABLE_CURL=OFF \
        -DLLVM_ENABLE_HTTPLIB=OFF \
        -DLLVM_ENABLE_LIBEDIT=OFF \
        -DLLVM_ENABLE_LIBPFM=OFF \
        -DLLVM_ENABLE_BACKTRACES=OFF \
        -DLLVM_ENABLE_CRASH_OVERRIDES=OFF \
        -DLLVM_ENABLE_PIC=ON \
        -DLLVM_ENABLE_RTTI=OFF \
        -DLLVM_ENABLE_EH=OFF \
        -DLLVM_ENABLE_THREADS=ON \
        -DLLVM_ENABLE_LTO=OFF \
        -DLLVM_APPEND_VC_REV=OFF \
        -DLLVM_BUILD_DOCS=OFF \
        -DLLVM_BUILD_TOOLS=OFF \
        -DLLVM_INCLUDE_TOOLS=OFF \
        -DLLVM_INCLUDE_TESTS=OFF \
        -DLLVM_INCLUDE_BENCHMARKS=OFF \
        -DLLVM_INCLUDE_EXAMPLES=OFF \
        -DLLVM_INCLUDE_UTILS=OFF \
        -DLLVM_ENABLE_BINDINGS=OFF \
        -DLLVM_ENABLE_OCAMLDOC=OFF \
        -DLLVM_ENABLE_WARNINGS=OFF \
        -DHAVE_FUTIMENS=0 \
        -DHAVE_BACKTRACE=0

    echo "==> [build-llvm-symbolize][$_arch] Building minimal LLVM symbolize static libraries"
    "$CMAKE_BIN" --build "$_out" -j"$NCPU" --target \
        LLVMDemangle \
        LLVMSupport \
        LLVMBinaryFormat \
        LLVMTargetParser \
        LLVMObject \
        LLVMDebugInfoDWARF \
        LLVMSymbolize

    # Verify all 7 required static libraries exist and match target architecture
    for lib in \
        libLLVMDemangle.a \
        libLLVMSupport.a \
        libLLVMBinaryFormat.a \
        libLLVMTargetParser.a \
        libLLVMObject.a \
        libLLVMDebugInfoDWARF.a \
        libLLVMSymbolize.a
    do
        _libpath="$_out/lib/$lib"
        [ -f "$_libpath" ] || { echo "FAIL: [$_arch] missing $_libpath" >&2; exit 1; }
        _la=$("$EDEN_LIPO" -archs "$_libpath")
        [ "$_la" = "$_slice" ] || { echo "FAIL: [$_arch] $_libpath arch=$_la != $_slice" >&2; exit 1; }
    done

    echo "BUILD-LLVM-SYMBOLIZE-PASS [$_arch] out=$_out"
}

for a in $PREBUILT_TODO; do
    build_arch "$a"
    prebuilt_pack_paths "$(pkg_name "$a")" "$BUILD" "llvm-symbolize-$a/lib/*.a" "llvm-symbolize-$a/include"
done

echo "BUILD-LLVM-SYMBOLIZE-ALL-PASS arches=$ARCHES"
