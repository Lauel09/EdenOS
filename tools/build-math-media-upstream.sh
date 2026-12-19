#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
# build-math-media-upstream.sh -- Reproducible out-of-tree dual-arch (arm64 + amd64)
# builder for EdenOS math & media upstream libraries:
#   - OpenBLAS 0.3.28       (BSD-3-Clause)
#   - PocketFFT C99         (BSD-3-Clause)
#   - Apple macosforge/alac (Apache-2.0)
#   - FFmpeg n7.1.2         (LGPL-2.1+, strictly --disable-gpl --disable-nonfree)
#
# Usage: tools/build-math-media-upstream.sh [--arch arm64|amd64|both] [--clean]
set -euo pipefail

export PATH="/opt/homebrew/bin:/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin"

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd -P)
BUILD_ROOT=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
THIRD_PARTY="$BUILD_ROOT/third_party"
TARBALL_DIR="$THIRD_PARTY/tarballs"
HOST_SDK=${HOST_SDK:-$(xcrun --show-sdk-path)}
JOBS=${JOBS:-$(sysctl -n hw.ncpu 2>/dev/null || echo 8)}

OPENBLAS_VER="0.3.28"
FFMPEG_TAG="n7.1.2"

OPENBLAS_URL="https://github.com/OpenMathLib/OpenBLAS/releases/download/v0.3.28/OpenBLAS-0.3.28.tar.gz"
POCKETFFT_REPO="https://github.com/malfet/pocketfft"
ALAC_REPO="https://github.com/macosforge/alac"
FFMPEG_REPO="https://github.com/FFmpeg/FFmpeg"

OPENBLAS_TARBALL="$TARBALL_DIR/OpenBLAS-${OPENBLAS_VER}.tar.gz"
OPENBLAS_SRC="$THIRD_PARTY/OpenBLAS-${OPENBLAS_VER}"
POCKETFFT_SRC="$THIRD_PARTY/pocketfft-c"
ALAC_SRC="$THIRD_PARTY/alac-macosforge"
FFMPEG_SRC="$THIRD_PARTY/ffmpeg-${FFMPEG_TAG}"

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

build_openblas_arch() {
    local arch="$1"
    local clang_arch="$arch"
    local ob_target="ARMV8"
    local min_ver="11.0"
    local cross_args=""
    if [ "$arch" = "amd64" ]; then
        clang_arch="x86_64"
        ob_target="GENERIC"
        min_ver="10.15"
        cross_args="CROSS=1"
    fi

    local prefix="$THIRD_PARTY/math-media-$arch"
    local work="$THIRD_PARTY/openblas-build-$arch"

    if [ "$CLEAN_BUILD" -eq 1 ]; then
        rm -rf "$work" "$prefix/lib/libopenblas.a" "$prefix/include/openblas"
    fi

    if [ -f "$prefix/lib/libopenblas.a" ] && [ -f "$prefix/include/openblas/cblas.h" ]; then
        local cur
        cur=$(lipo -archs "$prefix/lib/libopenblas.a" 2>/dev/null || true)
        if [ "$cur" = "$clang_arch" ]; then
            echo "[openblas-$arch] Using existing libopenblas.a ($cur)"
            return 0
        fi
    fi

    echo "[openblas-$arch] Building OpenBLAS ${OPENBLAS_VER} (TARGET=$ob_target, static CBLAS)..."
    rm -rf "$work"
    cp -cR "$OPENBLAS_SRC" "$work" 2>/dev/null || cp -R "$OPENBLAS_SRC" "$work"

    local cc_cmd="/usr/bin/clang -arch $clang_arch -mmacosx-version-min=$min_ver -isysroot $HOST_SDK -fno-common"
    if [ "$arch" = "amd64" ]; then
        cc_cmd="$cc_cmd -mno-avx -mno-avx2"
    fi

    (
        cd "$work"
        make -j"$JOBS" \
            TARGET="$ob_target" \
            BINARY=64 \
            $cross_args \
            HOSTCC=/usr/bin/clang \
            CC="$cc_cmd" \
            AR=/usr/bin/ar \
            RANLIB=/usr/bin/ranlib \
            NOFORTRAN=1 \
            ONLY_CBLAS=1 \
            NO_LAPACK=1 \
            NO_LAPACKE=1 \
            NO_SHARED=1 \
            USE_THREAD=0 \
            USE_OPENMP=0 \
            NO_AFFINITY=1 \
            NO_WARMUP=1 \
            DYNAMIC_ARCH=0 \
            libs
    )

    mkdir -p "$prefix/lib" "$prefix/include/openblas"
    cp -f "$work/libopenblas.a" "$prefix/lib/libopenblas.a"
    cp -f "$work/cblas.h" "$prefix/include/openblas/cblas.h"
    cp -f "$work/common.h" "$prefix/include/openblas/common.h" 2>/dev/null || true
    if [ -f "$work/openblas_config.h" ]; then
        cp -f "$work/openblas_config.h" "$prefix/include/openblas/openblas_config.h"
    elif [ -f "$work/config.h" ]; then
        cp -f "$work/config.h" "$prefix/include/openblas/openblas_config.h"
    fi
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

build_ffmpeg_arch() {
    local arch="$1"
    local clang_arch="$arch"
    local ff_arch="arm64"
    local min_ver="11.0"
    local extra_cfg=()
    local extra_cflags="-arch arm64 -mmacosx-version-min=11.0 -isysroot $HOST_SDK -O2 -fno-common"
    local extra_ldflags="-arch arm64 -mmacosx-version-min=11.0 -isysroot $HOST_SDK"

    if [ "$arch" = "amd64" ]; then
        clang_arch="x86_64"
        ff_arch="x86_64"
        min_ver="10.15"
        extra_cflags="-arch x86_64 -mmacosx-version-min=10.15 -isysroot $HOST_SDK -O2 -fno-common -mno-avx -mno-avx2"
        extra_ldflags="-arch x86_64 -mmacosx-version-min=10.15 -isysroot $HOST_SDK"
        extra_cfg+=(--enable-cross-compile --cpu=core2 --disable-avx --disable-avx2 --disable-avx512)
    fi

    local prefix="$THIRD_PARTY/math-media-$arch"
    local work="$THIRD_PARTY/ffmpeg-build-$arch"

    if [ "$CLEAN_BUILD" -eq 1 ]; then
        rm -rf "$work" \
            "$prefix/lib/libavcodec.a" "$prefix/lib/libavformat.a" \
            "$prefix/lib/libavutil.a" "$prefix/lib/libswresample.a"
    fi

    if [ -f "$prefix/lib/libavcodec.a" ] && [ -f "$prefix/lib/libavformat.a" ] && \
       [ -f "$prefix/lib/libavutil.a" ] && [ -f "$prefix/lib/libswresample.a" ]; then
        local cur
        cur=$(lipo -archs "$prefix/lib/libavcodec.a" 2>/dev/null || true)
        if [ "$cur" = "$clang_arch" ]; then
            echo "[ffmpeg-$arch] Using existing static FFmpeg libs ($cur)"
            return 0
        fi
    fi

    echo "[ffmpeg-$arch] Configuring FFmpeg ${FFMPEG_TAG} (strictly LGPL-2.1+, --disable-gpl --disable-nonfree)..."
    rm -rf "$work"
    mkdir -p "$work" "$prefix"

    (
        cd "$work"
        "$FFMPEG_SRC/configure" \
            --prefix="$prefix" \
            --arch="$ff_arch" \
            --target-os=darwin \
            --cc=/usr/bin/clang \
            --cxx=/usr/bin/clang++ \
            --ar=/usr/bin/ar \
            --ranlib=/usr/bin/ranlib \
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
            --disable-swscale \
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
            --enable-static \
            --disable-shared \
            --enable-pic \
            --disable-everything \
            --enable-protocol=file,pipe,data \
            --enable-demuxer=mov,mp3,flac,wav,aiff,caf,aac,ogg \
            --enable-muxer=mp4,ipod,adts,flac,wav,aiff,caf \
            --enable-parser=aac,aac_latm,mpegaudio,flac,opus \
            --enable-decoder=aac,aac_fixed,aac_latm,mp3,mp3float,mp2,mp2float,mp1,flac,alac,opus,vorbis,pcm_s16le,pcm_s16be,pcm_s24le,pcm_s24be,pcm_s32le,pcm_s32be,pcm_f32le,pcm_f32be,pcm_f64le,pcm_f64be,pcm_u8,pcm_s8 \
            --enable-encoder=aac,flac,alac,pcm_s16le,pcm_f32le \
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
        echo "[ffmpeg-$arch] Verified License: LGPL version 2.1 or later (CONFIG_GPL=0)"

        make -j"$JOBS"
        make install-libs install-headers
    )

    for lib in libavcodec.a libavformat.a libavutil.a libswresample.a; do
        verify_static_arch "$prefix/lib/$lib" "$clang_arch"
    done
}

build_all_for_arch() {
    local arch="$1"
    echo "=== Building math & media upstream libs for $arch ==="
    build_openblas_arch "$arch"
    build_pocketfft_arch "$arch"
    build_alac_arch "$arch"
    build_ffmpeg_arch "$arch"
}

fetch_sources

if [ "$ARCH_MODE" = "arm64" ] || [ "$ARCH_MODE" = "both" ]; then
    build_all_for_arch arm64
fi
if [ "$ARCH_MODE" = "amd64" ] || [ "$ARCH_MODE" = "both" ]; then
    build_all_for_arch amd64
fi

echo "=== build-math-media-upstream.sh DONE (arch=$ARCH_MODE) ==="
