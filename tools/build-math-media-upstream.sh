#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
# build-math-media-upstream.sh -- Reproducible out-of-tree dual-arch (arm64 + amd64)
# builder for EdenOS math & media upstream libraries:
#   - OpenBLAS 0.3.28       (BSD-3-Clause, static CBLAS)
#   - PocketFFT C99         (BSD-3-Clause, static)
#   - Apple macosforge/alac (Apache-2.0, static)
#   - speexdsp 1.2.1        (BSD-3-Clause, reused from contrib/speexdsp)
#   - libsamplerate 0.2.2   (BSD-2-Clause, shared .dylib)
#   - libopus 1.5.2         (BSD-3-Clause, shared .dylib)
#   - dav1d 1.5.0           (BSD-2-Clause, shared .dylib)
#   - OpenH264 2.5.0        (BSD-2-Clause, shared .dylib)
#   - FFmpeg n7.1.2         (LGPL-2.1+, strictly --disable-gpl --disable-nonfree, shared .dylibs)
#
# Usage: tools/build-math-media-upstream.sh [--arch arm64|amd64|both] [--clean] [--from-source]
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
export PATH="${BREW_PREFIX:+$BREW_PREFIX/bin:}/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin"

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd -P)
BUILD_ROOT=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
. "$ROOT/tools/build/host-tools.sh"
THIRD_PARTY="$BUILD_ROOT/third_party"
. "$ROOT/tools/lib/prebuilt-cache.sh"
TARBALL_DIR="$THIRD_PARTY/tarballs"
HOST_SDK=${HOST_SDK:-$(eden_find_sdk)}
TOOLCHAIN="$BUILD_ROOT/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain"
EDEN_CC="$TOOLCHAIN/usr/bin/clang"
EDEN_CXX="$TOOLCHAIN/usr/bin/clang++"
EDEN_AR="$TOOLCHAIN/usr/bin/ar"
EDEN_RANLIB="$TOOLCHAIN/usr/bin/ranlib"
JOBS=${JOBS:-$(sysctl -n hw.ncpu 2>/dev/null || echo 8)}

OPENBLAS_VER="0.3.28"
SAMPLERATE_VER="0.2.2"
OPUS_VER="1.5.2"
DAV1D_VER="1.5.0"
OPENH264_VER="2.5.0"
FFMPEG_TAG="n7.1.2"

OPENBLAS_URL="https://github.com/OpenMathLib/OpenBLAS/releases/download/v0.3.28/OpenBLAS-0.3.28.tar.gz"
POCKETFFT_REPO="https://github.com/malfet/pocketfft"
ALAC_REPO="https://github.com/macosforge/alac"
SAMPLERATE_URL="https://github.com/libsndfile/libsamplerate/releases/download/0.2.2/libsamplerate-0.2.2.tar.xz"
OPUS_URL="https://github.com/xiph/opus/releases/download/v1.5.2/opus-1.5.2.tar.gz"
DAV1D_URL="https://code.videolan.org/videolan/dav1d/-/archive/1.5.0/dav1d-1.5.0.tar.bz2"
OPENH264_URL="https://github.com/cisco/openh264/archive/refs/tags/v2.5.0.tar.gz"
FFMPEG_REPO="https://github.com/FFmpeg/FFmpeg"

OPENBLAS_TARBALL="$TARBALL_DIR/OpenBLAS-${OPENBLAS_VER}.tar.gz"
SAMPLERATE_TARBALL="$TARBALL_DIR/libsamplerate-${SAMPLERATE_VER}.tar.xz"
OPUS_TARBALL="$TARBALL_DIR/opus-${OPUS_VER}.tar.gz"
DAV1D_TARBALL="$TARBALL_DIR/dav1d-${DAV1D_VER}.tar.bz2"
OPENH264_TARBALL="$TARBALL_DIR/openh264-${OPENH264_VER}.tar.gz"

OPENBLAS_SRC="$THIRD_PARTY/OpenBLAS-${OPENBLAS_VER}"
POCKETFFT_SRC="$THIRD_PARTY/pocketfft-c"
ALAC_SRC="$THIRD_PARTY/alac-macosforge"
SAMPLERATE_SRC="$THIRD_PARTY/libsamplerate-${SAMPLERATE_VER}"
OPUS_SRC="$THIRD_PARTY/opus-${OPUS_VER}"
DAV1D_SRC="$THIRD_PARTY/dav1d-${DAV1D_VER}"
OPENH264_SRC="$THIRD_PARTY/openh264-${OPENH264_VER}"
FFMPEG_SRC="$THIRD_PARTY/ffmpeg-${FFMPEG_TAG}"

ARCH_MODE="both"
CLEAN_BUILD=0

while [ $# -gt 0 ]; do
    case "$1" in
        --arch)
            shift
            [ $# -gt 0 ] || { echo "usage: $0 [--arch arm64|amd64|both] [--clean] [--from-source]" >&2; exit 2; }
            ARCH_MODE="$1"
            ;;
        --arch=*)
            ARCH_MODE="${1#--arch=}"
            ;;
        --clean)
            CLEAN_BUILD=1
            EDEN_PREBUILT_FROM_SOURCE=1
            ;;
        --from-source)
            EDEN_PREBUILT_FROM_SOURCE=1
            ;;
        *)
            echo "usage: $0 [--arch arm64|amd64|both] [--clean] [--from-source]" >&2
            exit 2
            ;;
    esac
    shift
done

case "$ARCH_MODE" in
    arm64|amd64) ARCHES="$ARCH_MODE" ;;
    both) ARCHES="arm64 amd64" ;;
    *) echo "FAIL: unsupported --arch '$ARCH_MODE' (expected arm64|amd64|both)" >&2; exit 2 ;;
esac

run_meson() {
    if command -v meson >/dev/null 2>&1; then
        meson "$@"
    elif [ -d "$THIRD_PARTY/.mesa-pylib/mesonbuild" ]; then
        PYTHONPATH="$THIRD_PARTY/.mesa-pylib" /usr/bin/python3 -m mesonbuild.mesonmain "$@"
    else
        echo "FAIL: meson not found in PATH or $THIRD_PARTY/.mesa-pylib" >&2
        exit 1
    fi
}

eden_sdk_for_arch() {
    local sdk=""
    if [ "$1" = "amd64" ]; then
        if [ -n "${EDEN_SDKROOT:-}" ] && [ "$ARCH_MODE" != "both" ]; then
            sdk="$EDEN_SDKROOT"
        else
            sdk="$BUILD_ROOT/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-amd64.sdk"
        fi
        if [ -L "$sdk" ] || [ ! -d "$sdk/usr/include" ]; then
            echo "FAIL: amd64 SDK missing or symlinked at $sdk (refusing to fall back to arm64)" >&2
            exit 1
        fi
        echo "$sdk"
    elif [ -n "${EDEN_SDKROOT:-}" ] && [ "$ARCH_MODE" != "both" ]; then
        echo "$EDEN_SDKROOT"
    else
        echo "$BUILD_ROOT/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
    fi
}

sysroot_for_arch() {
    echo "$BUILD_ROOT/sysroot-$1"
}

fetch_sources() {
    mkdir -p "$TARBALL_DIR"

    if [ ! -f "$OPENBLAS_TARBALL" ]; then
        echo "[fetch] Downloading OpenBLAS ${OPENBLAS_VER} (BSD-3-Clause)..."
        curl -fL --retry 3 -o "$OPENBLAS_TARBALL" "$OPENBLAS_URL"
    fi
    if [ ! -f "$OPENBLAS_SRC/Makefile" ]; then
        echo "[extract] OpenBLAS ${OPENBLAS_VER} -> $OPENBLAS_SRC"
        rm -rf "$OPENBLAS_SRC"
        mkdir -p "$OPENBLAS_SRC"
        tar -xzf "$OPENBLAS_TARBALL" -C "$OPENBLAS_SRC" --strip-components=1
    fi

    if [ ! -f "$POCKETFFT_SRC/pocketfft.c" ]; then
        echo "[fetch] Cloning PocketFFT C99 (BSD-3-Clause)..."
        rm -rf "$POCKETFFT_SRC"
        git clone --depth 1 "$POCKETFFT_REPO" "$POCKETFFT_SRC"
    fi

    if [ ! -f "$ALAC_SRC/codec/ALACDecoder.cpp" ]; then
        echo "[fetch] Cloning Apple macosforge/alac (Apache-2.0)..."
        rm -rf "$ALAC_SRC"
        git clone --depth 1 "$ALAC_REPO" "$ALAC_SRC"
    fi

    if [ ! -f "$SAMPLERATE_TARBALL" ]; then
        echo "[fetch] Downloading libsamplerate ${SAMPLERATE_VER} (BSD-2-Clause)..."
        curl -fL --retry 3 -o "$SAMPLERATE_TARBALL" "$SAMPLERATE_URL"
    fi
    if [ ! -f "$SAMPLERATE_SRC/CMakeLists.txt" ]; then
        echo "[extract] libsamplerate ${SAMPLERATE_VER} -> $SAMPLERATE_SRC"
        rm -rf "$SAMPLERATE_SRC"
        mkdir -p "$SAMPLERATE_SRC"
        tar -xJf "$SAMPLERATE_TARBALL" -C "$SAMPLERATE_SRC" --strip-components=1
    fi

    if [ ! -f "$OPUS_TARBALL" ]; then
        echo "[fetch] Downloading libopus ${OPUS_VER} (BSD-3-Clause)..."
        curl -fL --retry 3 -o "$OPUS_TARBALL" "$OPUS_URL"
    fi
    if [ ! -f "$OPUS_SRC/CMakeLists.txt" ]; then
        echo "[extract] libopus ${OPUS_VER} -> $OPUS_SRC"
        rm -rf "$OPUS_SRC"
        mkdir -p "$OPUS_SRC"
        tar -xzf "$OPUS_TARBALL" -C "$OPUS_SRC" --strip-components=1
    fi

    if [ ! -f "$DAV1D_TARBALL" ]; then
        echo "[fetch] Downloading dav1d ${DAV1D_VER} (BSD-2-Clause)..."
        curl -fL --retry 3 -o "$DAV1D_TARBALL" "$DAV1D_URL"
    fi
    if [ ! -f "$DAV1D_SRC/meson.build" ]; then
        echo "[extract] dav1d ${DAV1D_VER} -> $DAV1D_SRC"
        rm -rf "$DAV1D_SRC"
        mkdir -p "$DAV1D_SRC"
        tar -xjf "$DAV1D_TARBALL" -C "$DAV1D_SRC" --strip-components=1
    fi

    if [ ! -f "$OPENH264_TARBALL" ]; then
        echo "[fetch] Downloading OpenH264 ${OPENH264_VER} (BSD-2-Clause)..."
        curl -fL --retry 3 -o "$OPENH264_TARBALL" "$OPENH264_URL"
    fi
    if [ ! -f "$OPENH264_SRC/Makefile" ]; then
        echo "[extract] OpenH264 ${OPENH264_VER} -> $OPENH264_SRC"
        rm -rf "$OPENH264_SRC"
        mkdir -p "$OPENH264_SRC"
        tar -xzf "$OPENH264_TARBALL" -C "$OPENH264_SRC" --strip-components=1
    fi

    if [ ! -f "$FFMPEG_SRC/configure" ]; then
        echo "[fetch] Cloning FFmpeg ${FFMPEG_TAG} (LGPL-2.1+)..."
        rm -rf "$FFMPEG_SRC"
        git clone --depth 1 --branch "$FFMPEG_TAG" "$FFMPEG_REPO" "$FFMPEG_SRC"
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
    printf "  OK  %-55s arch=%s\n" "${lib#$THIRD_PARTY/}" "$got"
}

verify_dylib_hygiene() {
    local lib="$1"
    local want_arch="$2"
    local want_id="$3"
    local got_arch got_id deps
    got_arch=$(lipo -archs "$lib" 2>/dev/null || true)
    if [ "$got_arch" != "$want_arch" ]; then
        echo "FAIL: $lib lipo -archs='$got_arch' expected='$want_arch'" >&2
        exit 1
    fi
    got_id=$(otool -D "$lib" | tail -n 1)
    if [ "$got_id" != "$want_id" ]; then
        echo "FAIL: $lib otool -D='$got_id' expected='$want_id'" >&2
        exit 1
    fi
    deps=$(otool -L "$lib" | tail -n +2)
    if echo "$deps" | grep -Eq "/opt/homebrew|/usr/local|/Users/|@rpath"; then
        echo "FAIL: $lib has leaked or non-canonical install path in otool -L:" >&2
        echo "$deps" >&2
        exit 1
    fi
    printf "  OK  %-45s arch=%-6s id=%s\n" "$(basename "$lib")" "$got_arch" "$got_id"
}

stage_dylib_family() {
    local arch="$1"
    local prefix="$2"
    local real_name="$3"
    local soname="$4"
    local link_name="$5"
    local sr sdk
    sr=$(sysroot_for_arch "$arch")
    sdk=$(eden_sdk_for_arch "$arch")

    for dest in "$sr/usr/lib" "$sdk/usr/lib"; do
        mkdir -p "$dest"
        cp -f "$prefix/lib/$real_name" "$dest/$real_name"
        chmod 0755 "$dest/$real_name"
        if [ "$soname" != "$real_name" ]; then
            ln -sfn "$real_name" "$dest/$soname"
        fi
        if [ "$link_name" != "$soname" ] && [ "$link_name" != "$real_name" ]; then
            ln -sfn "$soname" "$dest/$link_name"
        fi
    done
}

build_openblas_arch() {
    local arch="$1"
    local clang_arch="$arch"
    local ob_target="ARMV8"
    local min_ver="11.0"
    local cross_args=""
    local extra_make=""
    if [ "$arch" = "amd64" ]; then
        clang_arch="x86_64"
        ob_target="CORE2"
        min_ver="10.15"
        cross_args="CROSS=1"
        extra_make="NO_AVX=1 NO_AVX2=1 NO_AVX512=1"
    fi

    local prefix="$THIRD_PARTY/math-media-$arch"
    local work_lp64="$THIRD_PARTY/openblas-build-${arch}-lp64"
    local work_ilp64="$THIRD_PARTY/openblas-build-${arch}-ilp64"

    if [ "$CLEAN_BUILD" -eq 1 ]; then
        rm -rf "$work_lp64" "$work_ilp64" \
            "$prefix/lib/libopenblas.a" \
            "$prefix/lib/libopenblas_lp64.a" \
            "$prefix/lib/libopenblas_ilp64.a" \
            "$prefix/include/openblas"
    fi

    local need_lp64=1
    local need_ilp64=1
    if [ -f "$prefix/lib/libopenblas_lp64.a" ] && [ -f "$prefix/include/openblas/cblas.h" ]; then
        local cur_lp64
        cur_lp64=$(lipo -archs "$prefix/lib/libopenblas_lp64.a" 2>/dev/null || true)
        if [ "$cur_lp64" = "$clang_arch" ] && nm -gU "$prefix/lib/libopenblas_lp64.a" 2>/dev/null | grep -q " _dgesdd_$"; then
            echo "[openblas-$arch] Using existing libopenblas_lp64.a ($cur_lp64, full C_LAPACK)"
            need_lp64=0
        fi
    fi
    if [ -f "$prefix/lib/libopenblas_ilp64.a" ]; then
        local cur_ilp64
        cur_ilp64=$(lipo -archs "$prefix/lib/libopenblas_ilp64.a" 2>/dev/null || true)
        if [ "$cur_ilp64" = "$clang_arch" ] && nm -gU "$prefix/lib/libopenblas_ilp64.a" 2>/dev/null | grep -q " _dgesdd_64_$"; then
            echo "[openblas-$arch] Using existing libopenblas_ilp64.a ($cur_ilp64, full C_LAPACK ILP64)"
            need_ilp64=0
        fi
    fi

    local cc_cmd="/usr/bin/clang -arch $clang_arch -mmacosx-version-min=$min_ver -isysroot $HOST_SDK -fno-common -Wno-implicit-function-declaration -Wno-incompatible-pointer-types -Wno-deprecated-non-prototype"
    if [ "$arch" = "amd64" ]; then
        cc_cmd="$cc_cmd -mno-avx -mno-avx2"
    fi

    mkdir -p "$prefix/lib" "$prefix/include/openblas"

    if [ "$need_lp64" -eq 1 ]; then
        echo "[openblas-$arch] Pass 1 (LP64): Building OpenBLAS ${OPENBLAS_VER} (TARGET=$ob_target, C_LAPACK=1, libs+netlib)..."
        rm -rf "$work_lp64"
        cp -cR "$OPENBLAS_SRC" "$work_lp64" 2>/dev/null || cp -R "$OPENBLAS_SRC" "$work_lp64"
        (
            cd "$work_lp64"
            make -j"$JOBS" \
                TARGET="$ob_target" \
                BINARY=64 \
                $cross_args \
                $extra_make \
                HOSTCC=/usr/bin/clang \
                CC="$cc_cmd" \
                AR=/usr/bin/ar \
                RANLIB=/usr/bin/ranlib \
                NOFORTRAN=1 \
                ONLY_CBLAS=0 \
                NO_LAPACK=0 \
                NO_LAPACKE=1 \
                NO_SHARED=1 \
                USE_THREAD=0 \
                USE_OPENMP=0 \
                NO_AFFINITY=1 \
                NO_WARMUP=1 \
                DYNAMIC_ARCH=0 \
                INTERFACE64=0 \
                libs netlib
        )
        cp -f "$work_lp64/libopenblas.a" "$prefix/lib/libopenblas_lp64.a"
        /usr/bin/ranlib "$prefix/lib/libopenblas_lp64.a"
        ln -sfn libopenblas_lp64.a "$prefix/lib/libopenblas.a"
        cp -f "$work_lp64/cblas.h" "$prefix/include/openblas/cblas.h"
        cp -f "$work_lp64/common.h" "$prefix/include/openblas/common.h" 2>/dev/null || true
        if [ -f "$work_lp64/openblas_config.h" ]; then
            cp -f "$work_lp64/openblas_config.h" "$prefix/include/openblas/openblas_config.h"
        elif [ -f "$work_lp64/config.h" ]; then
            cp -f "$work_lp64/config.h" "$prefix/include/openblas/openblas_config.h"
        fi
    else
        ln -sfn libopenblas_lp64.a "$prefix/lib/libopenblas.a"
    fi

    if [ "$need_ilp64" -eq 1 ]; then
        echo "[openblas-$arch] Pass 2 (ILP64): Building OpenBLAS ${OPENBLAS_VER} (TARGET=$ob_target, INTERFACE64=1 SYMBOLSUFFIX=64_, C_LAPACK=1, libs+netlib)..."
        rm -rf "$work_ilp64"
        cp -cR "$OPENBLAS_SRC" "$work_ilp64" 2>/dev/null || cp -R "$OPENBLAS_SRC" "$work_ilp64"
        (
            cd "$work_ilp64"
            make -j"$JOBS" \
                TARGET="$ob_target" \
                BINARY=64 \
                $cross_args \
                $extra_make \
                HOSTCC=/usr/bin/clang \
                CC="$cc_cmd" \
                AR=/usr/bin/ar \
                RANLIB=/usr/bin/ranlib \
                NOFORTRAN=1 \
                ONLY_CBLAS=0 \
                NO_LAPACK=0 \
                NO_LAPACKE=1 \
                NO_SHARED=1 \
                USE_THREAD=0 \
                USE_OPENMP=0 \
                NO_AFFINITY=1 \
                NO_WARMUP=1 \
                DYNAMIC_ARCH=0 \
                INTERFACE64=1 \
                SYMBOLSUFFIX=64_ \
                libs netlib
        )
        local ilp64_raw="$work_ilp64/libopenblas64_.a"
        [ -f "$ilp64_raw" ] || ilp64_raw="$work_ilp64/libopenblas.a"
        local llvm_objcopy="$TOOLCHAIN/usr/bin/llvm-objcopy"
        if [ ! -x "$llvm_objcopy" ]; then
            llvm_objcopy="$(command -v llvm-objcopy 2>/dev/null || true)"
        fi
        if [ -z "$llvm_objcopy" ] || [ ! -x "$llvm_objcopy" ]; then
            if [ -n "${BREW_PREFIX:-}" ] && [ -x "$BREW_PREFIX/opt/llvm/bin/llvm-objcopy" ]; then
                llvm_objcopy="$BREW_PREFIX/opt/llvm/bin/llvm-objcopy"
            elif command -v brew >/dev/null 2>&1; then
                local _llvm_pfx
                _llvm_pfx="$(brew --prefix llvm 2>/dev/null || true)"
                [ -n "$_llvm_pfx" ] && [ -x "$_llvm_pfx/bin/llvm-objcopy" ] && llvm_objcopy="$_llvm_pfx/bin/llvm-objcopy"
            fi
        fi
        if [ -z "$llvm_objcopy" ] || [ ! -x "$llvm_objcopy" ]; then
            echo "FAIL: llvm-objcopy not found in toolchain, PATH, or Homebrew llvm" >&2
            exit 1
        fi
        local redef_file="$work_ilp64/ilp64-redefine-syms.txt"
        python3 - "$ilp64_raw" "$redef_file" << 'PYEOF'
import subprocess, sys
lib, out_path = sys.argv[1], sys.argv[2]
out = subprocess.check_output(["nm", "-gU", lib], text=True, stderr=subprocess.DEVNULL)
syms = set()
for line in out.splitlines():
    parts = line.split()
    if len(parts) == 3 and parts[1] in ("T", "D", "S", "B", "C", "R", "A"):
        syms.add(parts[2])
with open(out_path, "w") as f:
    for s in sorted(syms):
        f.write(f"{s} {s}64_\n")
PYEOF
        "$llvm_objcopy" --redefine-syms="$redef_file" "$ilp64_raw" "$prefix/lib/libopenblas_ilp64.a"
        /usr/bin/ranlib "$prefix/lib/libopenblas_ilp64.a"
    fi

    verify_static_arch "$prefix/lib/libopenblas_lp64.a" "$clang_arch"
    verify_static_arch "$prefix/lib/libopenblas_ilp64.a" "$clang_arch"
    verify_static_arch "$prefix/lib/libopenblas.a" "$clang_arch"
}

build_pocketfft_arch() {
    local arch="$1"
    local clang_arch="$arch"
    local min_ver="11.0"
    local extra_cflags=""
    if [ "$arch" = "amd64" ]; then
        clang_arch="x86_64"
        min_ver="10.15"
        extra_cflags="-mno-avx -mno-avx2"
    fi

    local prefix="$THIRD_PARTY/math-media-$arch"
    local work="$THIRD_PARTY/pocketfft-build-$arch"

    if [ "$CLEAN_BUILD" -eq 1 ]; then
        rm -rf "$work" "$prefix/lib/libpocketfft.a" "$prefix/include/pocketfft"
    fi

    if [ -f "$prefix/lib/libpocketfft.a" ] && [ -f "$prefix/include/pocketfft/pocketfft.h" ]; then
        local cur
        cur=$(lipo -archs "$prefix/lib/libpocketfft.a" 2>/dev/null || true)
        if [ "$cur" = "$clang_arch" ]; then
            echo "[pocketfft-$arch] Using existing libpocketfft.a ($cur)"
            return 0
        fi
    fi

    echo "[pocketfft-$arch] Building PocketFFT C99 (static)..."
    mkdir -p "$work" "$prefix/lib" "$prefix/include/pocketfft"
    /usr/bin/clang -arch "$clang_arch" -mmacosx-version-min="$min_ver" -isysroot "$HOST_SDK" \
        -O2 -std=c99 -fno-common -fPIC $extra_cflags \
        -I"$POCKETFFT_SRC" \
        -c "$POCKETFFT_SRC/pocketfft.c" -o "$work/pocketfft.o"
    /usr/bin/ar rcs "$prefix/lib/libpocketfft.a" "$work/pocketfft.o"
    /usr/bin/ranlib "$prefix/lib/libpocketfft.a"
    cp -f "$POCKETFFT_SRC/pocketfft.h" "$prefix/include/pocketfft/pocketfft.h"
    verify_static_arch "$prefix/lib/libpocketfft.a" "$clang_arch"
}

build_alac_arch() {
    local arch="$1"
    local clang_arch="$arch"
    local min_ver="11.0"
    local extra_cflags=""
    if [ "$arch" = "amd64" ]; then
        clang_arch="x86_64"
        min_ver="10.15"
        extra_cflags="-mno-avx -mno-avx2"
    fi

    local prefix="$THIRD_PARTY/math-media-$arch"
    local work="$THIRD_PARTY/alac-build-$arch"
    local codec_dir="$ALAC_SRC/codec"

    if [ "$CLEAN_BUILD" -eq 1 ]; then
        rm -rf "$work" "$prefix/lib/libalac.a" "$prefix/include/alac"
    fi

    if [ -f "$prefix/lib/libalac.a" ] && [ -f "$prefix/include/alac/ALACDecoder.h" ]; then
        local cur
        cur=$(lipo -archs "$prefix/lib/libalac.a" 2>/dev/null || true)
        if [ "$cur" = "$clang_arch" ]; then
            echo "[alac-$arch] Using existing libalac.a ($cur)"
            return 0
        fi
    fi

    echo "[alac-$arch] Building Apple macosforge/alac (Apache-2.0, static)..."
    rm -rf "$work"
    mkdir -p "$work" "$prefix/lib" "$prefix/include/alac"

    local common_flags="-arch $clang_arch -mmacosx-version-min=$min_ver -isysroot $HOST_SDK -O2 -fno-common -fPIC -DTARGET_OS_MAC=1 $extra_cflags -I$codec_dir"

    local c_srcs="EndianPortable.c ALACBitUtilities.c ag_dec.c ag_enc.c dp_dec.c dp_enc.c matrix_dec.c matrix_enc.c"
    local cpp_srcs="ALACDecoder.cpp ALACEncoder.cpp"
    local objs=()

    for f in $c_srcs; do
        local o="$work/${f%.c}.o"
        /usr/bin/clang $common_flags -Wno-unused-variable -Wno-unused-function -c "$codec_dir/$f" -o "$o"
        objs+=("$o")
    done
    for f in $cpp_srcs; do
        local o="$work/${f%.cpp}.o"
        /usr/bin/clang++ $common_flags -std=c++11 -Wno-unused-variable -Wno-deprecated-register -c "$codec_dir/$f" -o "$o"
        objs+=("$o")
    done

    /usr/bin/ar rcs "$prefix/lib/libalac.a" "${objs[@]}"
    /usr/bin/ranlib "$prefix/lib/libalac.a"
    cp -f "$codec_dir"/*.h "$prefix/include/alac/"
    verify_static_arch "$prefix/lib/libalac.a" "$clang_arch"
}

ensure_speexdsp_arch() {
    local arch="$1"
    local clang_arch="$arch"
    [ "$arch" = "amd64" ] && clang_arch="x86_64"
    local sr
    sr=$(sysroot_for_arch "$arch")

    if [ ! -f "$sr/usr/lib/libspeexdsp.1.dylib" ] || [ ! -f "$sr/usr/include/speex/speex_resampler.h" ]; then
        echo "[speexdsp-$arch] Staging existing contrib/speexdsp..."
        make -C "$ROOT/contrib/speexdsp" ARCH="$arch" CC="$EDEN_CC" install
    else
        echo "[speexdsp-$arch] Reusing staged contrib/speexdsp ($sr/usr/lib/libspeexdsp.1.dylib)"
    fi
    verify_dylib_hygiene "$sr/usr/lib/libspeexdsp.1.dylib" "$clang_arch" "/usr/lib/libspeexdsp.1.dylib"
}

build_libsamplerate_arch() {
    local arch="$1"
    local clang_arch="arm64"
    local triple="arm64-apple-darwin19"
    local extra_cflags=""
    if [ "$arch" = "amd64" ]; then
        clang_arch="x86_64"
        triple="x86_64-apple-darwin19"
        extra_cflags="-msse2 -mno-avx -mno-avx2"
    fi

    local sdk sr prefix work
    sdk=$(eden_sdk_for_arch "$arch")
    sr=$(sysroot_for_arch "$arch")
    prefix="$THIRD_PARTY/math-media-$arch"
    work="$THIRD_PARTY/libsamplerate-build-$arch"

    if [ "$CLEAN_BUILD" -eq 1 ]; then
        rm -rf "$work" "$prefix/lib"/libsamplerate* "$prefix/include/samplerate.h"
    fi

    if [ -f "$sr/usr/lib/libsamplerate.0.dylib" ] && [ -f "$prefix/include/samplerate.h" ] && [ "$CLEAN_BUILD" -eq 0 ]; then
        local cur
        cur=$(lipo -archs "$sr/usr/lib/libsamplerate.0.dylib" 2>/dev/null || true)
        if [ "$cur" = "$clang_arch" ]; then
            echo "[libsamplerate-$arch] Using existing libsamplerate.0.dylib ($cur)"
            verify_dylib_hygiene "$sr/usr/lib/libsamplerate.0.dylib" "$clang_arch" "/usr/lib/libsamplerate.0.dylib"
            return 0
        fi
    fi

    echo "[libsamplerate-$arch] Building libsamplerate ${SAMPLERATE_VER} (BSD-2-Clause, shared .dylib)..."
    rm -rf "$work"
    mkdir -p "$work" "$prefix"

    cmake -S "$SAMPLERATE_SRC" -B "$work" -G Ninja \
        -DCMAKE_POLICY_VERSION_MINIMUM=3.5 \
        -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_SYSTEM_NAME=Darwin \
        -DCMAKE_OSX_ARCHITECTURES="$clang_arch" \
        -DCMAKE_OSX_DEPLOYMENT_TARGET=10.15 \
        -DCMAKE_OSX_SYSROOT="$sdk" \
        -DCMAKE_C_COMPILER="$EDEN_CC" \
        -DCMAKE_C_FLAGS="-target $triple -O2 -fPIC $extra_cflags" \
        -DCMAKE_SHARED_LINKER_FLAGS="-target $triple -isysroot $sdk -mmacos-version-min=10.15" \
        -DCMAKE_INSTALL_PREFIX="$prefix" \
        -DCMAKE_INSTALL_NAME_DIR=/usr/lib \
        -DBUILD_SHARED_LIBS=ON \
        -DBUILD_TESTING=OFF \
        -DLIBSAMPLERATE_EXAMPLES=OFF
    cmake --build "$work" -j"$JOBS"
    cmake --install "$work"

    local real_lib
    real_lib=$(cd "$prefix/lib" && ls libsamplerate.0.*.dylib 2>/dev/null | head -n 1 || echo "libsamplerate.0.dylib")
    install_name_tool -id /usr/lib/libsamplerate.0.dylib "$prefix/lib/$real_lib"
    ln -sfn "$real_lib" "$prefix/lib/libsamplerate.0.dylib"
    ln -sfn libsamplerate.0.dylib "$prefix/lib/libsamplerate.dylib"

    stage_dylib_family "$arch" "$prefix" "$real_lib" "libsamplerate.0.dylib" "libsamplerate.dylib"
    mkdir -p "$sr/usr/include" "$sdk/usr/include"
    cp -f "$prefix/include/samplerate.h" "$sr/usr/include/samplerate.h"
    cp -f "$prefix/include/samplerate.h" "$sdk/usr/include/samplerate.h"
    verify_dylib_hygiene "$sr/usr/lib/libsamplerate.0.dylib" "$clang_arch" "/usr/lib/libsamplerate.0.dylib"
}

build_libopus_arch() {
    local arch="$1"
    local clang_arch="arm64"
    local triple="arm64-apple-darwin19"
    local extra_cflags=""
    local extra_cmake=()
    if [ "$arch" = "amd64" ]; then
        clang_arch="x86_64"
        triple="x86_64-apple-darwin19"
        extra_cflags="-msse2 -mno-avx -mno-avx2"
        extra_cmake+=(
            -DOPUS_X86_MAY_HAVE_AVX=OFF
            -DOPUS_X86_MAY_HAVE_AVX2=OFF
            -DOPUS_X86_PRESUME_AVX=OFF
            -DOPUS_X86_PRESUME_AVX2=OFF
        )
    fi

    local sdk sr prefix work
    sdk=$(eden_sdk_for_arch "$arch")
    sr=$(sysroot_for_arch "$arch")
    prefix="$THIRD_PARTY/math-media-$arch"
    work="$THIRD_PARTY/libopus-build-$arch"

    if [ "$CLEAN_BUILD" -eq 1 ]; then
        rm -rf "$work" "$prefix/lib"/libopus* "$prefix/include/opus"
    fi

    if [ -f "$sr/usr/lib/libopus.0.dylib" ] && [ -f "$prefix/include/opus/opus.h" ] && [ "$CLEAN_BUILD" -eq 0 ]; then
        local cur
        cur=$(lipo -archs "$sr/usr/lib/libopus.0.dylib" 2>/dev/null || true)
        if [ "$cur" = "$clang_arch" ]; then
            echo "[libopus-$arch] Using existing libopus.0.dylib ($cur)"
            verify_dylib_hygiene "$sr/usr/lib/libopus.0.dylib" "$clang_arch" "/usr/lib/libopus.0.dylib"
            return 0
        fi
    fi

    echo "[libopus-$arch] Building libopus ${OPUS_VER} (BSD-3-Clause, shared .dylib)..."
    rm -rf "$work"
    mkdir -p "$work" "$prefix"

    cmake -S "$OPUS_SRC" -B "$work" -G Ninja \
        -DCMAKE_POLICY_VERSION_MINIMUM=3.5 \
        -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_SYSTEM_NAME=Darwin \
        -DCMAKE_OSX_ARCHITECTURES="$clang_arch" \
        -DCMAKE_OSX_DEPLOYMENT_TARGET=10.15 \
        -DCMAKE_OSX_SYSROOT="$sdk" \
        -DCMAKE_C_COMPILER="$EDEN_CC" \
        -DCMAKE_C_FLAGS="-target $triple -O2 -fPIC $extra_cflags" \
        -DCMAKE_SHARED_LINKER_FLAGS="-target $triple -isysroot $sdk -mmacos-version-min=10.15" \
        -DCMAKE_INSTALL_PREFIX="$prefix" \
        -DCMAKE_INSTALL_NAME_DIR=/usr/lib \
        -DBUILD_SHARED_LIBS=ON \
        -DOPUS_BUILD_PROGRAMS=OFF \
        -DOPUS_BUILD_TESTING=OFF \
        -DOPUS_BUILD_SHARED_LIBRARY=ON \
        ${extra_cmake[@]+"${extra_cmake[@]}"}
    cmake --build "$work" -j"$JOBS"
    cmake --install "$work"

    local real_lib
    real_lib=$(cd "$prefix/lib" && ls libopus.0.*.dylib 2>/dev/null | head -n 1 || echo "libopus.0.dylib")
    install_name_tool -id /usr/lib/libopus.0.dylib "$prefix/lib/$real_lib"
    ln -sfn "$real_lib" "$prefix/lib/libopus.0.dylib"
    ln -sfn libopus.0.dylib "$prefix/lib/libopus.dylib"

    stage_dylib_family "$arch" "$prefix" "$real_lib" "libopus.0.dylib" "libopus.dylib"
    mkdir -p "$sr/usr/include/opus" "$sdk/usr/include/opus"
    cp -f "$prefix/include/opus"/*.h "$sr/usr/include/opus/"
    cp -f "$prefix/include/opus"/*.h "$sdk/usr/include/opus/"
    verify_dylib_hygiene "$sr/usr/lib/libopus.0.dylib" "$clang_arch" "/usr/lib/libopus.0.dylib"
}

build_dav1d_arch() {
    local arch="$1"
    local clang_arch="arm64"
    local cpu_family="aarch64"
    local cpu="arm64"
    local triple="arm64-apple-darwin19"
    local extra_c_args=""
    local enable_asm="true"
    if [ "$arch" = "amd64" ]; then
        clang_arch="x86_64"
        cpu_family="x86_64"
        cpu="core2"
        triple="x86_64-apple-darwin19"
        extra_c_args="'-msse2', '-mssse3', '-mno-avx', '-mno-avx2',"
        # dav1d x86_64 asm uses runtime CPUID dispatch (safe on TCG Penryn/SSSE3)
        enable_asm="true"
    fi

    local sdk sr prefix work cross_file
    sdk=$(eden_sdk_for_arch "$arch")
    sr=$(sysroot_for_arch "$arch")
    prefix="$THIRD_PARTY/math-media-$arch"
    work="$THIRD_PARTY/dav1d-build-$arch"
    cross_file="$work/meson-cross-$arch.ini"

    if [ "$CLEAN_BUILD" -eq 1 ]; then
        rm -rf "$work" "$prefix/lib"/libdav1d* "$prefix/include/dav1d"
    fi

    if [ -f "$sr/usr/lib/libdav1d.7.dylib" ] && [ -f "$prefix/include/dav1d/dav1d.h" ] && [ "$CLEAN_BUILD" -eq 0 ]; then
        local cur
        cur=$(lipo -archs "$sr/usr/lib/libdav1d.7.dylib" 2>/dev/null || true)
        if [ "$cur" = "$clang_arch" ]; then
            echo "[dav1d-$arch] Using existing libdav1d.7.dylib ($cur)"
            verify_dylib_hygiene "$sr/usr/lib/libdav1d.7.dylib" "$clang_arch" "/usr/lib/libdav1d.7.dylib"
            return 0
        fi
    fi

    echo "[dav1d-$arch] Building dav1d ${DAV1D_VER} (BSD-2-Clause, Meson cross-file, shared .dylib)..."
    rm -rf "$work"
    mkdir -p "$work" "$prefix"

    cat > "$cross_file" <<EOF
[binaries]
c = '$EDEN_CC'
ar = '$EDEN_AR'
strip = '/usr/bin/strip'
nasm = '$(command -v nasm || echo nasm)'
pkgconfig = '$(command -v pkg-config)'

[built-in options]
c_args = ['-target', '$triple', '-arch', '$clang_arch', '-isysroot', '$sdk', '-mmacos-version-min=10.15', $extra_c_args '-O2']
c_link_args = ['-target', '$triple', '-arch', '$clang_arch', '-isysroot', '$sdk', '-mmacos-version-min=10.15', '-fuse-ld=lld']

[host_machine]
system = 'darwin'
cpu_family = '$cpu_family'
cpu = '$cpu'
endian = 'little'
EOF

    run_meson setup "$work/build" "$DAV1D_SRC" \
        --cross-file "$cross_file" \
        --prefix "$prefix" \
        --buildtype release \
        --default-library shared \
        -Denable_tools=false \
        -Denable_tests=false \
        -Denable_examples=false \
        -Denable_docs=false \
        -Denable_asm="$enable_asm"
    if command -v meson >/dev/null 2>&1; then
        ninja -C "$work/build" -j"$JOBS"
        ninja -C "$work/build" install
    else
        PYTHONPATH="$THIRD_PARTY/.mesa-pylib" ninja -C "$work/build" -j"$JOBS"
        PYTHONPATH="$THIRD_PARTY/.mesa-pylib" ninja -C "$work/build" install
    fi

    local real_lib="libdav1d.7.dylib"
    install_name_tool -id /usr/lib/libdav1d.7.dylib "$prefix/lib/$real_lib"
    ln -sfn "$real_lib" "$prefix/lib/libdav1d.dylib"

    stage_dylib_family "$arch" "$prefix" "$real_lib" "libdav1d.7.dylib" "libdav1d.dylib"
    mkdir -p "$sr/usr/include/dav1d" "$sdk/usr/include/dav1d"
    cp -f "$prefix/include/dav1d"/*.h "$sr/usr/include/dav1d/"
    cp -f "$prefix/include/dav1d"/*.h "$sdk/usr/include/dav1d/"
    verify_dylib_hygiene "$sr/usr/lib/libdav1d.7.dylib" "$clang_arch" "/usr/lib/libdav1d.7.dylib"
}

build_openh264_arch() {
    local arch="$1"
    local clang_arch="arm64"
    local oh_arch="arm64"
    local triple="arm64-apple-darwin19"
    local extra_cflags=""
    local asm_args="USE_ASM=Yes"
    if [ "$arch" = "amd64" ]; then
        clang_arch="x86_64"
        oh_arch="x86_64"
        triple="x86_64-apple-darwin19"
        extra_cflags="-msse2 -mno-avx -mno-avx2"
        asm_args="USE_ASM=Yes HAVE_AVX2=No"
    fi

    local sdk sr prefix work
    sdk=$(eden_sdk_for_arch "$arch")
    sr=$(sysroot_for_arch "$arch")
    prefix="$THIRD_PARTY/math-media-$arch"
    work="$THIRD_PARTY/openh264-build-$arch"

    if [ "$CLEAN_BUILD" -eq 1 ]; then
        rm -rf "$work" "$prefix/lib"/libopenh264* "$prefix/include/wels"
    fi

    if [ -f "$sr/usr/lib/libopenh264.7.dylib" ] && [ -f "$prefix/include/wels/codec_api.h" ] && [ "$CLEAN_BUILD" -eq 0 ]; then
        local cur
        cur=$(lipo -archs "$sr/usr/lib/libopenh264.7.dylib" 2>/dev/null || true)
        if [ "$cur" = "$clang_arch" ]; then
            echo "[openh264-$arch] Using existing libopenh264.7.dylib ($cur)"
            verify_dylib_hygiene "$sr/usr/lib/libopenh264.7.dylib" "$clang_arch" "/usr/lib/libopenh264.7.dylib"
            return 0
        fi
    fi

    echo "[openh264-$arch] Building OpenH264 ${OPENH264_VER} (BSD-2-Clause, $asm_args, shared .dylib)..."
    rm -rf "$work"
    cp -cR "$OPENH264_SRC" "$work" 2>/dev/null || cp -R "$OPENH264_SRC" "$work"

    local cc_flags="-target $triple -arch $clang_arch -isysroot $sdk -mmacos-version-min=10.15 $extra_cflags"
    (
        cd "$work"
        make -j"$JOBS" \
            OS=darwin \
            ARCH="$oh_arch" \
            $asm_args \
            CC="$EDEN_CC" \
            CXX="$EDEN_CXX" \
            AR="$EDEN_AR" \
            PREFIX="$prefix" \
            CFLAGS_OPT="-O2 $cc_flags" \
            LDFLAGS="$cc_flags" \
            SHAREDLIB_DIR="$prefix/lib" \
            install-shared
    )

    local real_lib
    real_lib=$(cd "$prefix/lib" && ls libopenh264.2.5.*.dylib 2>/dev/null | head -n 1 || echo "libopenh264.7.dylib")
    install_name_tool -id /usr/lib/libopenh264.7.dylib "$prefix/lib/$real_lib"
    ln -sfn "$real_lib" "$prefix/lib/libopenh264.7.dylib"
    ln -sfn libopenh264.7.dylib "$prefix/lib/libopenh264.dylib"

    # Ensure pkg-config file points to $prefix
    mkdir -p "$prefix/lib/pkgconfig"
    if [ -f "$work/openh264.pc" ]; then
        cp -f "$work/openh264.pc" "$prefix/lib/pkgconfig/openh264.pc"
    fi

    stage_dylib_family "$arch" "$prefix" "$real_lib" "libopenh264.7.dylib" "libopenh264.dylib"
    mkdir -p "$sr/usr/include/wels" "$sdk/usr/include/wels"
    cp -f "$prefix/include/wels"/*.h "$sr/usr/include/wels/"
    cp -f "$prefix/include/wels"/*.h "$sdk/usr/include/wels/"
    verify_dylib_hygiene "$sr/usr/lib/libopenh264.7.dylib" "$clang_arch" "/usr/lib/libopenh264.7.dylib"
}

build_ffmpeg_arch() {
    local arch="$1"
    local clang_arch="arm64"
    local ff_arch="arm64"
    local triple="arm64-apple-darwin19"
    local extra_cfg=(--enable-cross-compile)
    local sdk sr prefix work
    sdk=$(eden_sdk_for_arch "$arch")
    sr=$(sysroot_for_arch "$arch")
    prefix="$THIRD_PARTY/math-media-$arch"
    work="$THIRD_PARTY/ffmpeg-build-$arch"

    local extra_cflags="-target $triple -arch arm64 -mmacos-version-min=10.15 -isysroot $sdk -O2 -fno-common -D_MALLOC_NP_H_ -I$prefix/include"
    local extra_ldflags="-target $triple -arch arm64 -mmacos-version-min=10.15 -isysroot $sdk -L$prefix/lib"

    if [ "$arch" = "amd64" ]; then
        clang_arch="x86_64"
        ff_arch="x86_64"
        triple="x86_64-apple-darwin19"
        extra_cflags="-target $triple -arch x86_64 -mmacos-version-min=10.15 -isysroot $sdk -O2 -fno-common -D_MALLOC_NP_H_ -msse2 -mno-avx -mno-avx2 -I$prefix/include"
        extra_ldflags="-target $triple -arch x86_64 -mmacos-version-min=10.15 -isysroot $sdk -L$prefix/lib"
        extra_cfg+=(--cpu=core2 --disable-avx --disable-avx2 --disable-avx512)
    fi

    # Remove any legacy static FFmpeg archives so nothing can link them statically
    rm -f "$prefix/lib/libavcodec.a" "$prefix/lib/libavformat.a" \
          "$prefix/lib/libavutil.a" "$prefix/lib/libswresample.a" "$prefix/lib/libswscale.a"

    if [ "$CLEAN_BUILD" -eq 1 ]; then
        rm -rf "$work" \
            {"$prefix/lib","$sr/usr/lib"}/lib{avcodec,avformat,avutil,swresample,swscale}.*dylib
    fi

    if [ -f "$sr/usr/lib/libavcodec.61.dylib" ] && [ -f "$sr/usr/lib/libavformat.61.dylib" ] && \
       [ -f "$sr/usr/lib/libavutil.59.dylib" ] && [ -f "$sr/usr/lib/libswresample.5.dylib" ] && \
       [ -f "$sr/usr/lib/libswscale.8.dylib" ] && [ "$CLEAN_BUILD" -eq 0 ]; then
        local cur
        cur=$(lipo -archs "$sr/usr/lib/libavcodec.61.dylib" 2>/dev/null || true)
        if [ "$cur" = "$clang_arch" ] && [ -f "$work/config.h" ] && grep -q "^#define CONFIG_GPL 0" "$work/config.h"; then
            echo "[ffmpeg-$arch] Using existing shared FFmpeg .dylibs ($cur, CONFIG_GPL=0)"
            verify_dylib_hygiene "$sr/usr/lib/libavutil.59.dylib" "$clang_arch" "/usr/lib/libavutil.59.dylib"
            verify_dylib_hygiene "$sr/usr/lib/libswresample.5.dylib" "$clang_arch" "/usr/lib/libswresample.5.dylib"
            verify_dylib_hygiene "$sr/usr/lib/libswscale.8.dylib" "$clang_arch" "/usr/lib/libswscale.8.dylib"
            verify_dylib_hygiene "$sr/usr/lib/libavcodec.61.dylib" "$clang_arch" "/usr/lib/libavcodec.61.dylib"
            verify_dylib_hygiene "$sr/usr/lib/libavformat.61.dylib" "$clang_arch" "/usr/lib/libavformat.61.dylib"
            return 0
        fi
    fi

    echo "[ffmpeg-$arch] Configuring FFmpeg ${FFMPEG_TAG} (LGPL-2.1+, SHARED .dylibs, libdav1d+libopenh264+libopus)..."
    rm -rf "$work"
    mkdir -p "$work" "$prefix"

    (
        cd "$work"
        PKG_CONFIG_LIBDIR="$prefix/lib/pkgconfig" \
        PKG_CONFIG_PATH="$prefix/lib/pkgconfig" \
        "$FFMPEG_SRC/configure" \
            --prefix="$prefix" \
            --shlibdir="/usr/lib" \
            --arch="$ff_arch" \
            --target-os=darwin \
            --cc="$EDEN_CC" \
            --cxx="$EDEN_CXX" \
            --host-cc="/usr/bin/clang" \
            --ar="$EDEN_AR" \
            --ranlib="$EDEN_RANLIB" \
            --pkg-config="$(command -v pkg-config)" \
            --extra-cflags="$extra_cflags" \
            --extra-ldflags="$extra_ldflags" \
            ${extra_cfg[@]+"${extra_cfg[@]}"} \
            --disable-gpl \
            --disable-nonfree \
            --disable-version3 \
            --disable-programs \
            --disable-doc \
            --disable-network \
            --disable-autodetect \
            --disable-avdevice \
            --disable-avfilter \
            --enable-swscale \
            --disable-videotoolbox \
            --disable-audiotoolbox \
            --disable-coreimage \
            --disable-metal \
            --disable-securetransport \
            --disable-appkit \
            --disable-avfoundation \
            --disable-iconv \
            --disable-bzlib \
            --disable-lzma \
            --disable-zlib \
            --enable-shared \
            --disable-static \
            --enable-pic \
            --enable-libdav1d \
            --enable-libopenh264 \
            --enable-libopus \
            --disable-everything \
            --enable-protocol=file,pipe,data \
            --enable-demuxer=mov,matroska,mp3,flac,wav,aiff,caf,aac,ogg \
            --enable-muxer=mp4,ipod,adts,flac,wav,aiff,caf,ogg,webm,matroska \
            --enable-parser=aac,aac_latm,mpegaudio,flac,opus,vorbis,h264,hevc,vp8,vp9,av1,mjpeg \
            --enable-decoder=h264,hevc,vp8,vp9,av1,libdav1d,mjpeg,prores,aac,aac_fixed,aac_latm,mp3,mp3float,mp2,mp2float,mp1,flac,alac,opus,libopus,vorbis,pcm_s16le,pcm_s16be,pcm_s24le,pcm_s24be,pcm_s32le,pcm_s32be,pcm_f32le,pcm_f32be,pcm_f64le,pcm_f64be,pcm_u8,pcm_s8 \
            --enable-encoder=aac,flac,libopus,alac,pcm_s16le,pcm_f32le,libopenh264,mjpeg,prores \
            --enable-bsf=h264_mp4toannexb,hevc_mp4toannexb,aac_adtstoasc,extract_extradata \
            | tee "$work/configure.log"

        # Mandatory license check: confirm LGPL-2.1+ and zero GPL
        if ! grep -q "License: LGPL version 2.1 or later" "$work/configure.log"; then
            echo "FAIL: FFmpeg license is NOT LGPL 2.1+! Check $work/configure.log" >&2
            exit 1
        fi
        if grep -q "^#define CONFIG_GPL 1" "$work/config.h"; then
            echo "FAIL: CONFIG_GPL is enabled in FFmpeg config.h!" >&2
            exit 1
        fi
        if ! grep -q "^#define CONFIG_GPL 0" "$work/config.h"; then
            echo "FAIL: CONFIG_GPL=0 not explicitly set in FFmpeg config.h!" >&2
            exit 1
        fi
        echo "[ffmpeg-$arch] Verified License: LGPL version 2.1 or later (CONFIG_GPL=0)"

        make -j"$JOBS"
        make install-headers
        # Install shared libs into $prefix/lib using SHLIBDIR override so install_name stays /usr/lib/*
        make install-libs SHLIBDIR="$prefix/lib"
    )

    # Normalize install names & inter-lib references to /usr/lib/<soname>
    local ff_specs=(
        "libavutil:59"
        "libswresample:5"
        "libswscale:8"
        "libavcodec:61"
        "libavformat:61"
    )
    for spec in "${ff_specs[@]}"; do
        local base="${spec%%:*}"
        local major="${spec##*:}"
        local soname="${base}.${major}.dylib"
        local real_lib
        real_lib=$(cd "$prefix/lib" && ls "${base}.${major}".*.dylib 2>/dev/null | head -n 1 || echo "$soname")
        install_name_tool -id "/usr/lib/$soname" "$prefix/lib/$real_lib"
        # Rewrite any $prefix/lib or build-path refs to /usr/lib/<soname>
        local dep
        otool -L "$prefix/lib/$real_lib" | tail -n +2 | awk '{print $1}' | while IFS= read -r dep; do
            case "$dep" in
                "$prefix/lib/"*|"$work/"*)
                    local bname
                    bname=$(basename "$dep")
                    install_name_tool -change "$dep" "/usr/lib/$bname" "$prefix/lib/$real_lib"
                    ;;
            esac
        done

        ln -sfn "$real_lib" "$prefix/lib/$soname"
        ln -sfn "$soname" "$prefix/lib/${base}.dylib"
        stage_dylib_family "$arch" "$prefix" "$real_lib" "$soname" "${base}.dylib"
        verify_dylib_hygiene "$sr/usr/lib/$soname" "$clang_arch" "/usr/lib/$soname"
    done

    # Stage headers into SDK/sysroot for clean framework builds
    for inc_dir in libavutil libswresample libswscale libavcodec libavformat; do
        mkdir -p "$sr/usr/include/$inc_dir" "$sdk/usr/include/$inc_dir"
        cp -f "$prefix/include/$inc_dir"/*.h "$sr/usr/include/$inc_dir/"
        cp -f "$prefix/include/$inc_dir"/*.h "$sdk/usr/include/$inc_dir/"
    done
}

build_all_for_arch() {
    local arch="$1"
    echo "=== Building math & media upstream libs for $arch ==="
    build_openblas_arch "$arch"
    build_pocketfft_arch "$arch"
    build_alac_arch "$arch"
    ensure_speexdsp_arch "$arch"
    build_libsamplerate_arch "$arch"
    build_libopus_arch "$arch"
    build_dav1d_arch "$arch"
    build_openh264_arch "$arch"
    build_ffmpeg_arch "$arch"
}

# Put the shared libraries and headers of a restored prefix into the sysroot and SDK.
stage_prebuilt_arch() {
    local arch="$1"
    local prefix="$THIRD_PARTY/math-media-$arch"
    local soname link dest
    for soname in libsamplerate.0 libopus.0 libdav1d.7 libopenh264.7 \
        libavutil.59 libswresample.5 libswscale.8 libavcodec.61 libavformat.61; do
        link="$prefix/lib/$soname.dylib"
        stage_dylib_family "$arch" "$prefix" "$(basename "$(readlink "$link" || echo "$link")")" \
            "$soname.dylib" "${soname%.*}.dylib"
    done
    for dest in "$(sysroot_for_arch "$arch")" "$(eden_sdk_for_arch "$arch")"; do
        mkdir -p "$dest/usr/include"
        cp -R "$prefix/include"/{samplerate.h,opus,dav1d,wels,libavutil,libswresample,libswscale,libavcodec,libavformat} \
            "$dest/usr/include/"
    done
    ensure_speexdsp_arch "$arch"
}

pack_arch() {
    local prefix="$THIRD_PARTY/math-media-$1" pc
    # The archive is unpacked under other build roots.
    for pc in "$prefix"/lib/pkgconfig/*.pc; do
        sed "s|$prefix|\${pcfiledir}/../..|g" "$pc" > "$pc.tmp"
        mv "$pc.tmp" "$pc"
    done
    # The media gates check FFmpeg's licence flags in config.h.
    prebuilt_pack_paths "$(pkg_name "$1")" "$BUILD_ROOT" "third_party/math-media-$1/lib" \
        "third_party/math-media-$1/include" "third_party/ffmpeg-build-$1/config.h"
}

TC_SRC="$ROOT/Developer/Default.xctoolchain"
RECIPE=$(prebuilt_recipe_hash "@$ROOT/tools/build-math-media-upstream.sh" "@$TC_SRC/llvm" "@$TC_SRC/cctools")
pkg_name() { prebuilt_pkg_name math-media "ffmpeg-$FFMPEG_TAG" "$1" "$RECIPE"; }

prebuilt_restore_arches "$BUILD_ROOT" pkg_name $ARCHES
if [ -n "$PREBUILT_TODO" ]; then
    CLEAN_BUILD=1 # never cache leftovers of an older recipe under this one's hash
    fetch_sources
fi
for arch in $ARCHES; do
    case " $PREBUILT_TODO " in
        *" $arch "*)
            build_all_for_arch "$arch"
            pack_arch "$arch"
            ;;
        *) stage_prebuilt_arch "$arch" ;;
    esac
done

echo "=== build-math-media-upstream.sh DONE (arch=$ARCH_MODE) ==="
