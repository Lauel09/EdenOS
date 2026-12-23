#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# build-swift-core.sh — Reproducible dual-arch (arm64 + amd64) builder for
# upstream Swift stdlib libswiftCore.dylib with CommandLine and SIMD vector
# support enabled:
#   - SwiftCore_ENABLE_COMMANDLINE_SUPPORT=ON
#   - SwiftCore_ENABLE_VECTOR_TYPES=ON
#
# Enforces -march=penryn -mno-avx -mno-avx2 -mno-fma on amd64 so libswiftCore
# contains zero AVX/AVX2/FMA instructions for QEMU TCG -cpu Penryn.
# Backed by tools/lib/prebuilt-cache.sh for clean-clone binary restore.
#
# Usage:
#   sh tools/build-swift-core.sh [--arch arm64|amd64|x86_64|both] [--from-source] [--clean]

set -eu
. "$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)/lib/toolchain-env.sh"

BREW_PREFIX="${HOMEBREW_PREFIX:-}"
if [ -z "$BREW_PREFIX" ]; then
    if command -v brew >/dev/null 2>&1; then
        BREW_PREFIX="$(brew --prefix 2>/dev/null || true)"
    elif [ -x /opt/homebrew/bin/brew ]; then # probe
        BREW_PREFIX="$(/opt/homebrew/bin/brew --prefix 2>/dev/null || true)"
    elif [ -x /usr/local/bin/brew ]; then # probe
        BREW_PREFIX="$(/usr/local/bin/brew --prefix 2>/dev/null || true)"
    fi
fi
export PATH="${BREW_PREFIX:+$BREW_PREFIX/bin:}/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin"

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd -P)
PARENT=$(CDPATH= cd -- "$ROOT/.." && pwd -P)
BUILD_ROOT=$(CDPATH= cd -- "${BUILD_ROOT:-${EDEN_BUILD_DIR:-$PARENT/build}}" && pwd -P)
COORD="${EDEN_COORD_DIR:-$PARENT/coord}"
LOCK="${EDEN_BUILDLOCK:-$COORD/buildlock}"

. "$ROOT/tools/lib/prebuilt-cache.sh"

SWIFT_CORE_VER="6.2.0"
SWIFT_SRC="${EDEN_SWIFT_SRC:-$BUILD_ROOT/swift-src/swift}"
HOST_SDK="${HOST_SDK:-$(eden_find_sdk)}"
CC_BIN="${CC:-$(eden_find_host_clang)}"
CXX_BIN="${CXX:-$(eden_find_host_clangxx)}"
SWIFTC_BIN="${SWIFTC:-$(eden_find_swiftc)}"
JOBS="${JOBS:-$(sysctl -n hw.ncpu 2>/dev/null || echo 8)}"

ARCH_MODE="both"
CLEAN_BUILD=0

usage() {
    echo "Usage: $0 [--arch arm64|amd64|x86_64|both] [--from-source] [--clean]"
}

while [ $# -gt 0 ]; do
    case "$1" in
        --arch)
            shift
            [ $# -gt 0 ] || { usage >&2; exit 2; }
            ARCH_MODE="$1"
            ;;
        --arch=*)
            ARCH_MODE="${1#--arch=}"
            ;;
        --from-source)
            EDEN_PREBUILT_FROM_SOURCE=1
            ;;
        --clean)
            CLEAN_BUILD=1
            EDEN_PREBUILT_FROM_SOURCE=1
            ;;
        -h|--help)
            usage
            exit 0
            ;;
        *)
            echo "FAIL: unknown argument: $1" >&2
            usage >&2
            exit 2
            ;;
    esac
    shift
done

case "$ARCH_MODE" in
    arm64|amd64) ARCHES="$ARCH_MODE" ;;
    x86_64)      ARCHES="amd64" ;;
    both)        ARCHES="arm64 amd64" ;;
    *)           echo "FAIL: invalid --arch '$ARCH_MODE' (expected arm64|amd64|x86_64|both)" >&2; exit 2 ;;
esac

BL=0
acquire_lock() {
    mkdir -p "$COORD"
    _dl=$(( $(date +%s) + 300 ))
    until mkdir "$LOCK" 2>/dev/null; do
        _o=$(awk '{print $2; exit}' "$LOCK/owner" 2>/dev/null || true)
        if [ -n "$_o" ] && ! kill -0 "$_o" 2>/dev/null; then
            rm -rf "$LOCK"
            continue
        fi
        [ "$(date +%s)" -lt "$_dl" ] || { echo "FAIL: timeout waiting for buildlock $LOCK" >&2; exit 1; }
        sleep 1
    done
    BL=1
    printf 'build-swift-core %s %s\n' "$$" "$(date)" > "$LOCK/owner"
}

release_lock() {
    [ "$BL" = 0 ] || { rm -rf "$LOCK"; BL=0; }
}
trap release_lock EXIT INT TERM

verify_libswiftcore() {
    _arch="$1"
    _dylib="$2"

    [ -f "$_dylib" ] || { echo "FAIL: [$_arch] missing $_dylib" >&2; exit 1; }

    _got_id=$(otool -D "$_dylib" | tail -n +2 | head -n 1)
    if [ "$_got_id" != "/usr/lib/swift/libswiftCore.dylib" ]; then
        echo "FAIL: [$_arch] install_name='$_got_id' expected='/usr/lib/swift/libswiftCore.dylib'" >&2
        exit 1
    fi

    sh "$ROOT/tools/fleet/verify-bin.sh" "$_arch" "$_dylib"

    _missing=0
    _found=0
    for _sym in \
        '_$ss11CommandLineO10unsafeArgvSpySpys4Int8VGSgGvgZ' \
        '_$ss11CommandLineO4argcs5Int32VvgZ' \
        '_$ss4SIMDPsE11descriptionSSvg' \
        '_$ss5SIMD2VMn' \
        '_$ss5SIMD4VMn' \
        '_$ss5SIMD4VyxGs4SIMDsMc'
    do
        if nm -gU "$_dylib" | grep -qF " $_sym"; then
            _found=$((_found + 1))
        else
            echo "FAIL: [$_arch] libswiftCore.dylib missing required symbol $_sym" >&2
            _missing=1
        fi
    done

    if [ "$_missing" -ne 0 ]; then
        echo "FAIL: [$_arch] required CommandLine/SIMD symbol check failed (${_found}/6)" >&2
        exit 1
    fi

    _total=$(nm -gU "$_dylib" | wc -l | tr -d ' ')
    echo "  OK  [$_arch] libswiftCore.dylib verified (exports=$_total, required=6/6)"
}

stage_arch() {
    _arch="$1"
    _stage_swift="$BUILD_ROOT/swift-core-${_arch}/stage/usr/lib/swift"
    _sysroot="$BUILD_ROOT/sysroot-${_arch}"
    _dst_swift="$_sysroot/usr/lib/swift"

    verify_libswiftcore "$_arch" "$_stage_swift/libswiftCore.dylib"

    acquire_lock
    mkdir -p "$_dst_swift"
    cp -f "$_stage_swift/libswiftCore.dylib" "$_dst_swift/libswiftCore.dylib.new.$$"
    chmod 0755 "$_dst_swift/libswiftCore.dylib.new.$$"
    mv -f "$_dst_swift/libswiftCore.dylib.new.$$" "$_dst_swift/libswiftCore.dylib"

    if [ -d "$_stage_swift/Swift.swiftmodule" ]; then
        mkdir -p "$_dst_swift/Swift.swiftmodule"
        cp -R "$_stage_swift/Swift.swiftmodule/"* "$_dst_swift/Swift.swiftmodule/"
    fi
    release_lock

    verify_libswiftcore "$_arch" "$_dst_swift/libswiftCore.dylib"
}

build_arch() {
    _arch="$1"
    if [ "$_arch" = "arm64" ]; then
        _slice="arm64"
        _c_arch_flags=""
        _swift_arch_flags=""
    else
        _slice="x86_64"
        _c_arch_flags="-march=penryn -mno-avx -mno-avx2 -mno-fma"
        _swift_arch_flags="-Xcc -march=penryn -Xcc -mno-avx -Xcc -mno-avx2 -Xcc -mno-fma -Xllvm -mattr=-avx,-avx2,-fma"
    fi

    _core_src="$SWIFT_SRC/Runtimes/Core"
    if [ ! -f "$_core_src/CMakeLists.txt" ]; then
        echo "FAIL: upstream Swift Core runtime source not found at $_core_src" >&2
        exit 1
    fi

    command -v cmake >/dev/null 2>&1 || { echo "FAIL: cmake not found on PATH" >&2; exit 1; }
    command -v ninja >/dev/null 2>&1 || { echo "FAIL: ninja not found on PATH" >&2; exit 1; }

    _ccache_args=""
    _ccache_bin=$(command -v ccache 2>/dev/null || true)
    if [ -n "$_ccache_bin" ]; then
        export CCACHE_DIR="${CCACHE_DIR:-$BUILD_ROOT/ccache}"
        mkdir -p "$CCACHE_DIR"
    fi

    _bdir="$BUILD_ROOT/swift-src/build-core-${_arch}"
    _stage_dir="$BUILD_ROOT/swift-core-${_arch}/stage"
    _stage_swift="$_stage_dir/usr/lib/swift"

    if [ "$CLEAN_BUILD" -eq 1 ]; then
        rm -rf "$_bdir"
    fi
    mkdir -p "$_bdir"

    _cxx_flags="-DEDEN_DISABLE_DISPATCH_SWIFT_JOB=1 -DEDEN_OLD_OBJC_ISA=1"
    if [ -n "$_c_arch_flags" ]; then
        _cxx_flags="$_cxx_flags $_c_arch_flags"
    fi

    echo "==> [build-swift-core][$_arch] Configuring upstream SwiftCore ($_slice, CommandLine=ON, VectorTypes=ON)"
    set -- \
        -S "$_core_src" \
        -B "$_bdir" \
        -G Ninja \
        -DCMAKE_BUILD_TYPE=Release \
        -DBUILD_SHARED_LIBS=ON \
        -DCMAKE_C_COMPILER="$CC_BIN" \
        -DCMAKE_CXX_COMPILER="$CXX_BIN" \
        -DCMAKE_Swift_COMPILER="$SWIFTC_BIN" \
        -DCMAKE_OSX_ARCHITECTURES="$_slice" \
        -DCMAKE_OSX_DEPLOYMENT_TARGET=11.0 \
        -DCMAKE_OSX_SYSROOT="$HOST_SDK" \
        -DCMAKE_Swift_COMPILER_TARGET="${_slice}-apple-macos11.0" \
        -DCMAKE_C_FLAGS="$_c_arch_flags" \
        -DCMAKE_CXX_FLAGS="$_cxx_flags" \
        -DCMAKE_Swift_FLAGS="$_swift_arch_flags" \
        -DSwiftCore_ENABLE_COMMANDLINE_SUPPORT=ON \
        -DSwiftCore_ENABLE_VECTOR_TYPES=ON \
        -DSwiftCore_ENABLE_CONCURRENCY=ON \
        -DSwiftCore_ENABLE_LIBRARY_EVOLUTION=ON \
        -DSwiftCore_ENABLE_OBJC_INTEROP=ON \
        -DSwiftCore_ENABLE_ONONESUPPORT=ON \
        -DSwiftCore_ENABLE_PRESPECIALIZATION=ON \
        -DSwiftCore_ENABLE_REFLECTION=ON \
        -DSwiftCore_ENABLE_UNICODE_DATA=ON \
        -DSwiftCore_ENABLE_FILESYSTEM_SUPPORT=ON \
        -DSwiftCore_ENABLE_STDIN=ON \
        -DSwiftCore_ENABLE_TYPE_PRINTING=ON \
        -DSwiftCore_ENABLE_SHORT_MANGLING_LOOKUPS=ON \
        -DSwiftCore_ENABLE_RUNTIME_OS_VERSIONING=ON \
        -DSwiftCore_ENABLE_CRASH_REPORTER_CLIENT=ON \
        -DSwiftCore_ENABLE_FATALERROR_BACKTRACE=ON \
        -DSwiftCore_ENABLE_OS_TRACE_LAZY_INIT=ON \
        -DSwiftCore_ENABLE_OVERRIDABLE_RETAIN_RELEASE=ON \
        -DSwiftCore_ENABLE_INTERNAL_CHECKS=OFF \
        -DSwiftCore_ENABLE_ENVIRONMENT=OFF \
        -DSwiftCore_ENABLE_BACKTRACING=OFF \
        -DSwiftCore_ENABLE_BACKDEPLOYMENT_SUPPORT=OFF \
        -DSwiftCore_THREADING_PACKAGE=DARWIN \
        -DSwiftCore_CONCURRENCY_GLOBAL_EXECUTOR=dispatch

    if [ -n "$_ccache_bin" ]; then
        set -- "$@" \
            -DCMAKE_C_COMPILER_LAUNCHER="$_ccache_bin" \
            -DCMAKE_CXX_COMPILER_LAUNCHER="$_ccache_bin"
    fi

    cmake "$@"

    echo "==> [build-swift-core][$_arch] Building swiftCore (jobs=$JOBS)"
    ninja -C "$_bdir" -j "$JOBS" swiftCore

    _built_dylib="$_bdir/core/libswiftCore.dylib"
    [ -f "$_built_dylib" ] || { echo "FAIL: [$_arch] build did not produce $_built_dylib" >&2; exit 1; }

    rm -rf "$_stage_dir"
    mkdir -p "$_stage_swift/Swift.swiftmodule"
    cp -f "$_built_dylib" "$_stage_swift/libswiftCore.dylib"
    chmod 0755 "$_stage_swift/libswiftCore.dylib"

    install_name_tool -id /usr/lib/swift/libswiftCore.dylib "$_stage_swift/libswiftCore.dylib"
    for _dep in $(otool -L "$_stage_swift/libswiftCore.dylib" | tail -n +2 | awk '{print $1}' | grep '^@rpath/' || true); do
        _base="${_dep#@rpath/}"
        install_name_tool -change "$_dep" "/usr/lib/swift/$_base" "$_stage_swift/libswiftCore.dylib"
    done
    codesign -f -s - "$_stage_swift/libswiftCore.dylib" >/dev/null 2>&1 || true

    if [ -d "$_bdir/core/Swift.swiftmodule" ]; then
        cp -R "$_bdir/core/Swift.swiftmodule/"* "$_stage_swift/Swift.swiftmodule/"
    fi
    if [ -f "$_bdir/core/Swift.swiftinterface" ]; then
        cp -f "$_bdir/core/Swift.swiftinterface" "$_stage_swift/Swift.swiftmodule/${_slice}-apple-macos.swiftinterface"
    fi
    if [ -f "$_bdir/core/Swift.private.swiftinterface" ]; then
        cp -f "$_bdir/core/Swift.private.swiftinterface" "$_stage_swift/Swift.swiftmodule/${_slice}-apple-macos.private.swiftinterface"
    fi

    verify_libswiftcore "$_arch" "$_stage_swift/libswiftCore.dylib"
    stage_arch "$_arch"
}

RECIPE=$(prebuilt_recipe_hash "@$ROOT/tools/build-swift-core.sh" "swift-core-${SWIFT_CORE_VER}-cmdline-simd-v1")
pkg_name() { prebuilt_pkg_name swift-core "$SWIFT_CORE_VER" "$1" "$RECIPE"; }

prebuilt_restore_arches "$BUILD_ROOT" pkg_name $ARCHES
for _arch in $ARCHES; do
    case " $PREBUILT_TODO " in
        *" $_arch "*)
            build_arch "$_arch"
            prebuilt_pack_paths "$(pkg_name "$_arch")" "$BUILD_ROOT" "swift-core-${_arch}/stage"
            ;;
        *)
            stage_arch "$_arch"
            ;;
    esac
done

echo "BUILD-SWIFT-CORE-PASS arches=$ARCHES"
