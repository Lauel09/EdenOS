#!/usr/bin/env bash
# SPDX-License-Identifier: MPL-2.0
#
# Dual-arch (arm64 + amd64) cross-build and sysroot staging script for
# EdenOS P8-IMG-3 ImageIO codecs:
#   - libwebp 1.6.0 (BSD-3-Clause): libwebp, libwebpdemux, libwebpmux, libsharpyuv
#   - libavif 1.4.2 (BSD-2-Clause): linked against sysroot libdav1d.7.dylib (no vendored dav1d)
#   - TinyEXR 1.0.13 (BSD-3-Clause): TINYEXR_USE_MINIZ=0 against in-tree Libraries/zlib
#   - BSD/lib/libtiff (-Dwebp=ON): linked against sysroot libwebp.7.dylib
#   - BSD/lib/libjpeg (libjpeg-turbo static): for fast IDCT subsampled JPEG thumbnails
#
# Usage:
#   bash tools/build-imageio-codecs.sh [--arch arm64|amd64|both] [--clean] [--from-source]

set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
BUILD_ROOT="${BUILD_ROOT:-$(cd "$ROOT/.." && pwd)/build}"
. "$ROOT/tools/lib/toolchain-env.sh"
. "$ROOT/tools/lib/prebuilt-cache.sh"

THIRD_PARTY="$BUILD_ROOT/third_party"
TARBALLS="$THIRD_PARTY/tarballs"
SRC_BASE="$THIRD_PARTY/src"
WORK_BASE="$THIRD_PARTY/work-imageio-codecs"

ARCH_ARG="both"
CLEAN=0

while [ $# -gt 0 ]; do
    case "$1" in
        --arch) ARCH_ARG="$2"; shift 2 ;;
        --arch=*) ARCH_ARG="${1#--arch=}"; shift ;;
        --clean) CLEAN=1; EDEN_PREBUILT_FROM_SOURCE=1; shift ;;
        --from-source) EDEN_PREBUILT_FROM_SOURCE=1; shift ;;
        -h|--help)
            echo "Usage: $0 [--arch arm64|amd64|both] [--clean] [--from-source]"
            exit 0
            ;;
        *) echo "Unknown arg: $1" >&2; exit 2 ;;
    esac
done

case "$ARCH_ARG" in
    arm64|amd64) ARCHES="$ARCH_ARG" ;;
    both) ARCHES="arm64 amd64" ;;
    *) echo "ERROR: invalid --arch '$ARCH_ARG' (use arm64|amd64|both)" >&2; exit 2 ;;
esac

LIBWEBP_VER="1.6.0"
LIBAVIF_VER="1.4.2"
TINYEXR_VER="1.0.13"

LIBWEBP_URL="https://storage.googleapis.com/downloads.webmproject.org/releases/webp/libwebp-1.6.0.tar.gz"
LIBAVIF_URL="https://github.com/AOMediaCodec/libavif/archive/v1.4.2/libavif-1.4.2.tar.gz"
TINYEXR_GIT="https://github.com/syoyo/tinyexr.git"

LIBWEBP_SRC="$SRC_BASE/libwebp-${LIBWEBP_VER}"
LIBAVIF_SRC="$SRC_BASE/libavif-${LIBAVIF_VER}"
TINYEXR_SRC="$SRC_BASE/tinyexr-${TINYEXR_VER}"
NCPU="$(eden_host_nproc)"

fetch_tarball() {
    local name="$1" url="$2"
    local dest="$TARBALLS/$name"
    if [ -s "$dest" ]; then
        echo "[fetch] cached: $dest"
        return 0
    fi
    echo "[fetch] downloading $name ..."
    curl -fSL --retry 3 -o "$dest.tmp" "$url"
    mv "$dest.tmp" "$dest"
}

unpack_tarball() {
    local tarball="$1" marker_dir="$2"
    if [ -d "$marker_dir" ]; then
        echo "[unpack] already unpacked: $marker_dir"
        return 0
    fi
    mkdir -p "$marker_dir"
    tar -xzf "$tarball" -C "$marker_dir" --strip-components=1
}

fetch_all_sources() {
    mkdir -p "$TARBALLS" "$SRC_BASE" "$WORK_BASE"
    fetch_tarball "libwebp-${LIBWEBP_VER}.tar.gz" "$LIBWEBP_URL"
    fetch_tarball "libavif-${LIBAVIF_VER}.tar.gz" "$LIBAVIF_URL"
    unpack_tarball "$TARBALLS/libwebp-${LIBWEBP_VER}.tar.gz" "$LIBWEBP_SRC"
    unpack_tarball "$TARBALLS/libavif-${LIBAVIF_VER}.tar.gz" "$LIBAVIF_SRC"

    if [ ! -f "$TINYEXR_SRC/tinyexr.h" ]; then
        echo "[fetch] cloning tinyexr v${TINYEXR_VER} ..."
        rm -rf "$TINYEXR_SRC"
        git clone --depth 1 --branch "v${TINYEXR_VER}" "$TINYEXR_GIT" "$TINYEXR_SRC"
    else
        echo "[fetch] cached: $TINYEXR_SRC"
    fi
}

fixup_dylib_ids() {
    local libdir="$1"
    shift
    local dylibs=("$@")
    for f in "${dylibs[@]}"; do
        [ -f "$f" ] || continue
        [ -L "$f" ] && continue
        local base major_id
        base="$(basename "$f")"
        # Normalize libfoo.X.Y.Z.dylib -> libfoo.X.dylib for Mach-O LC_ID_DYLIB
        major_id="$(printf '%s' "$base" | sed -E 's/^([^.]+\.[0-9]+)\.[0-9.]+\.dylib$/\1.dylib/')"
        if [ -e "$libdir/$major_id" ]; then
            "$EDEN_INSTALL_NAME_TOOL" -id "/usr/lib/$major_id" "$f"
        else
            "$EDEN_INSTALL_NAME_TOOL" -id "/usr/lib/$base" "$f"
        fi
        "$EDEN_OTOOL" -L "$f" | tail -n +2 | awk '{print $1}' | while IFS= read -r dep; do
            local depbase dep_major
            depbase="$(basename "$dep")"
            dep_major="$(printf '%s' "$depbase" | sed -E 's/^([^.]+\.[0-9]+)\.[0-9.]+\.dylib$/\1.dylib/')"
            case "$dep" in
                @rpath/*|"$WORK_BASE"/*|"$BUILD_ROOT"/*|"$ROOT"/*|/usr/local/*|/usr/lib/*.dylib)
                    if [ "$dep" != "/usr/lib/$dep_major" ] && [ -e "$libdir/$dep_major" ]; then
                        "$EDEN_INSTALL_NAME_TOOL" -change "$dep" "/usr/lib/$dep_major" "$f"
                    elif [ "$dep" != "/usr/lib/$depbase" ] && [ -e "$libdir/$depbase" ]; then
                        "$EDEN_INSTALL_NAME_TOOL" -change "$dep" "/usr/lib/$depbase" "$f"
                    fi
                    ;;
            esac
        done
    done
}

verify_dylibs() {
    local expected_arch="$1"
    local sysroot="$2"
    shift 2
    local libs=("$@")
    local fails=0
    echo "=== Verifying $expected_arch dylibs in $sysroot/usr/lib ==="
    for name in "${libs[@]}"; do
        local p="$sysroot/usr/lib/$name"
        if [ ! -f "$p" ]; then
            echo "FAIL: missing $p" >&2
            fails=$((fails + 1))
            continue
        fi
        local archs id deps
        archs="$("$EDEN_LIPO" -archs "$p")"
        id="$("$EDEN_OTOOL" -D "$p" | tail -n 1)"
        deps="$("$EDEN_OTOOL" -L "$p" | tail -n +2 | awk '{print $1}')"
        echo "  $name: arch=[$archs] id=[$id]"
        if [ "$archs" != "$expected_arch" ]; then
            echo "FAIL: $name expected arch $expected_arch, got $archs" >&2
            fails=$((fails + 1))
        fi
        if [ "$id" != "/usr/lib/$name" ]; then
            echo "FAIL: $name expected id /usr/lib/$name, got $id" >&2
            fails=$((fails + 1))
        fi
        if printf '%s\n' "$deps" | grep -qE '(/opt/homebrew|/usr/local/Cellar|/Users/|@rpath)'; then
            echo "FAIL: $name has leaked dependency:" >&2
            printf '%s\n' "$deps" | grep -E '(/opt/homebrew|/usr/local/Cellar|/Users/|@rpath)' >&2
            fails=$((fails + 1))
        fi
    done
    if [ "$fails" -ne 0 ]; then
        echo "ERROR: $fails hygiene failures on $expected_arch" >&2
        exit 1
    fi
}

resolve_arch_sdk() {
    local arch="$1"
    if [ "$arch" = "amd64" ] && [ -f "$ROOT/out/amd64-sdk/usr/lib/libSystem.B.dylib" ]; then
        printf '%s\n' "$ROOT/out/amd64-sdk"
    else
        printf '%s\n' "$EDEN_SDKROOT"
    fi
}

build_arch() {
    local arch="$1"
    unset EDEN_SYSROOT EDEN_SDKROOT
    eden_toolchain_init "$arch"
    [ -x "$EDEN_CC" ] || { echo "ERROR: EdenOS toolchain clang not found at $EDEN_CC" >&2; exit 1; }

    local CC="$EDEN_CC" CXX="$EDEN_CXX" AR="$EDEN_AR" RANLIB="$EDEN_RANLIB"
    local clang_arch="$EDEN_CLANG_ARCH" cmake_proc="$EDEN_CLANG_ARCH" sysroot="$EDEN_SYSROOT"
    local sdk="$(resolve_arch_sdk "$arch")"
    local extra_flags=""
    if [ "$arch" = "amd64" ]; then
        extra_flags="-mno-avx -mno-avx2 -mno-fma -mno-f16c"
    fi

    if [ ! -d "$sysroot/usr/lib" ]; then
        echo "ERROR: sysroot missing: $sysroot" >&2
        exit 1
    fi
    if [ ! -f "$sysroot/usr/lib/libdav1d.7.dylib" ]; then
        echo "ERROR: libdav1d.7.dylib not found in $sysroot/usr/lib (required for libavif)" >&2
        exit 1
    fi

    local work="$WORK_BASE/$arch"
    local stage="$work/stage"
    if [ "$CLEAN" -eq 1 ]; then
        rm -rf "$work"
    fi
    mkdir -p "$work" "$stage/lib" "$stage/include"

    local common_cflags="-arch $clang_arch -mmacosx-version-min=11.0 --sysroot=$sdk -isystem $sysroot/usr/include -O2 -fPIC $extra_flags"
    local common_cxxflags="$common_cflags"
    local common_ldflags="-arch $clang_arch -mmacosx-version-min=11.0 --sysroot=$sdk -L$sysroot/usr/lib -Wl,-search_paths_first"

    echo "============================================================"
    echo "Building P8-IMG-3 ImageIO codecs for $arch ($clang_arch)"
    echo "  sysroot: $sysroot"
    echo "  sdk:     $sdk"
    echo "============================================================"

    # 1. libwebp 1.6.0
    echo "--- [$arch] Building libwebp $LIBWEBP_VER ---"
    local webp_bld="$work/libwebp"
    rm -rf "$webp_bld"
    cmake -S "$ROOT/contrib/libwebp" -B "$webp_bld" \
        -DCMAKE_SYSTEM_NAME=Darwin \
        -DCMAKE_SYSTEM_PROCESSOR="$cmake_proc" \
        -DCMAKE_OSX_ARCHITECTURES="$clang_arch" \
        -DCMAKE_OSX_SYSROOT="$sdk" \
        -DCMAKE_OSX_DEPLOYMENT_TARGET=11.0 \
        -DCMAKE_C_COMPILER="$CC" \
        -DCMAKE_AR="$AR" \
        -DCMAKE_RANLIB="$RANLIB" \
        -DCMAKE_C_FLAGS="$common_cflags" \
        -DCMAKE_SHARED_LINKER_FLAGS="$common_ldflags" \
        -DCMAKE_INSTALL_PREFIX="$stage" \
        -DCMAKE_INSTALL_NAME_DIR="/usr/lib" \
        -DCMAKE_MACOSX_RPATH=OFF \
        -DCMAKE_IGNORE_PREFIX_PATH="/opt/homebrew;/usr/local" \
        -DLIBWEBP_SRC_DIR="$LIBWEBP_SRC" \
        $( [ "$arch" = "amd64" ] && echo "-DWEBP_ENABLE_SIMD=OFF" || echo "-DWEBP_ENABLE_SIMD=ON" )
    cmake --build "$webp_bld" -j "$NCPU"
    cmake --install "$webp_bld"

    mkdir -p "$sysroot/usr/lib" "$sysroot/usr/include" "$sdk/usr/lib" "$sdk/usr/include"
    cp -a "$stage/lib"/libsharpyuv*.dylib "$stage/lib"/libwebp*.dylib "$sysroot/usr/lib/"
    cp -a "$stage/include/webp" "$sysroot/usr/include/"
    fixup_dylib_ids "$sysroot/usr/lib" "$sysroot/usr/lib"/libsharpyuv*.dylib "$sysroot/usr/lib"/libwebp*.dylib
    cp -a "$sysroot/usr/lib"/libsharpyuv*.dylib "$sysroot/usr/lib"/libwebp*.dylib "$sdk/usr/lib/"
    cp -a "$stage/include/webp" "$sdk/usr/include/"

    # 2. libavif 1.4.2 (linked against staged libdav1d.7.dylib)
    echo "--- [$arch] Building libavif $LIBAVIF_VER ---"
    local avif_bld="$work/libavif"
    rm -rf "$avif_bld"
    cmake -S "$ROOT/contrib/libavif" -B "$avif_bld" \
        -DCMAKE_SYSTEM_NAME=Darwin \
        -DCMAKE_SYSTEM_PROCESSOR="$cmake_proc" \
        -DCMAKE_OSX_ARCHITECTURES="$clang_arch" \
        -DCMAKE_OSX_SYSROOT="$sdk" \
        -DCMAKE_OSX_DEPLOYMENT_TARGET=11.0 \
        -DCMAKE_C_COMPILER="$CC" \
        -DCMAKE_AR="$AR" \
        -DCMAKE_RANLIB="$RANLIB" \
        -DCMAKE_C_FLAGS="$common_cflags" \
        -DCMAKE_SHARED_LINKER_FLAGS="$common_ldflags" \
        -DCMAKE_INSTALL_PREFIX="$stage" \
        -DCMAKE_INSTALL_NAME_DIR="/usr/lib" \
        -DCMAKE_MACOSX_RPATH=OFF \
        -DCMAKE_IGNORE_PREFIX_PATH="/opt/homebrew;/usr/local" \
        -DCMAKE_PREFIX_PATH="$sysroot/usr" \
        -DDAV1D_INCLUDE_DIR="$sysroot/usr/include" \
        -DDAV1D_LIBRARY="$sysroot/usr/lib/libdav1d.7.dylib" \
        -DLIBAVIF_SRC_DIR="$LIBAVIF_SRC"
    cmake --build "$avif_bld" -j "$NCPU"
    cmake --install "$avif_bld"

    cp -a "$stage/lib"/libavif*.dylib "$sysroot/usr/lib/"
    cp -a "$stage/include/avif" "$sysroot/usr/include/"
    fixup_dylib_ids "$sysroot/usr/lib" "$sysroot/usr/lib"/libavif*.dylib
    cp -a "$sysroot/usr/lib"/libavif*.dylib "$sdk/usr/lib/"
    cp -a "$stage/include/avif" "$sdk/usr/include/"

    # 3. TinyEXR 1.0.13 (static libtinyexr.a against in-tree Libraries/zlib)
    echo "--- [$arch] Building TinyEXR $TINYEXR_VER ---"
    local exr_bld="$work/tinyexr"
    rm -rf "$exr_bld"
    cmake -S "$ROOT/contrib/tinyexr" -B "$exr_bld" \
        -DCMAKE_SYSTEM_NAME=Darwin \
        -DCMAKE_SYSTEM_PROCESSOR="$cmake_proc" \
        -DCMAKE_OSX_ARCHITECTURES="$clang_arch" \
        -DCMAKE_OSX_SYSROOT="$sdk" \
        -DCMAKE_OSX_DEPLOYMENT_TARGET=11.0 \
        -DCMAKE_CXX_COMPILER="$CXX" \
        -DCMAKE_AR="$AR" \
        -DCMAKE_RANLIB="$RANLIB" \
        -DCMAKE_CXX_FLAGS="$common_cxxflags" \
        -DCMAKE_INSTALL_PREFIX="$stage" \
        -DTINYEXR_SRC_DIR="$TINYEXR_SRC" \
        -DEDEN_ZLIB_INC_DIR="$ROOT/Libraries/zlib"
    cmake --build "$exr_bld" -j "$NCPU"
    cmake --install "$exr_bld"

    cp -f "$stage/lib/libtinyexr.a" "$sysroot/usr/lib/libtinyexr.a"
    cp -f "$stage/include/tinyexr.h" "$sysroot/usr/include/tinyexr.h"
    cp -f "$stage/lib/libtinyexr.a" "$sdk/usr/lib/libtinyexr.a"
    cp -f "$stage/include/tinyexr.h" "$sdk/usr/include/tinyexr.h"

    # 4. BSD/lib/libjpeg (libjpeg-turbo static archive + headers for IDCT subsampling)
    echo "--- [$arch] Building BSD/lib/libjpeg (libjpeg-turbo) ---"
    local jpeg_bld="$work/libjpeg"
    rm -rf "$jpeg_bld"
    cmake -S "$ROOT/BSD/lib/libjpeg" -B "$jpeg_bld" \
        -DCMAKE_POLICY_VERSION_MINIMUM=3.5 \
        -DCMAKE_SYSTEM_NAME=Darwin \
        -DCMAKE_SYSTEM_PROCESSOR="$cmake_proc" \
        -DCMAKE_OSX_ARCHITECTURES="$clang_arch" \
        -DCMAKE_OSX_SYSROOT="$sdk" \
        -DCMAKE_OSX_DEPLOYMENT_TARGET=11.0 \
        -DCMAKE_C_COMPILER="$CC" \
        -DCMAKE_AR="$AR" \
        -DCMAKE_RANLIB="$RANLIB" \
        -DCMAKE_C_FLAGS="$common_cflags" \
        -DCMAKE_INSTALL_PREFIX="$stage" \
        -DENABLE_SHARED=OFF \
        -DENABLE_STATIC=ON \
        -DWITH_TURBOJPEG=OFF \
        -DWITH_SIMD=OFF \
        -DCMAKE_IGNORE_PREFIX_PATH="/opt/homebrew;/usr/local"
    cmake --build "$jpeg_bld" --target jpeg-static -j "$NCPU"
    cp -f "$jpeg_bld/libjpeg.a" "$sysroot/usr/lib/libjpeg.a"
    cp -f "$jpeg_bld/libjpeg.a" "$sdk/usr/lib/libjpeg.a"
    for h in jpeglib.h jmorecfg.h jerror.h; do
        cp -f "$ROOT/BSD/lib/libjpeg/$h" "$sysroot/usr/include/$h"
        cp -f "$ROOT/BSD/lib/libjpeg/$h" "$sdk/usr/include/$h"
    done
    cp -f "$jpeg_bld/jconfig.h" "$sysroot/usr/include/jconfig.h"
    cp -f "$jpeg_bld/jconfig.h" "$sdk/usr/include/jconfig.h"

    # 5. BSD/lib/libtiff with -Dwebp=ON (shared libtiff.6.dylib + headers)
    echo "--- [$arch] Building BSD/lib/libtiff (-Dwebp=ON) ---"
    local tiff_bld="$work/libtiff"
    rm -rf "$tiff_bld"
    cmake -S "$ROOT/BSD/lib/libtiff" -B "$tiff_bld" \
        -DCMAKE_POLICY_VERSION_MINIMUM=3.5 \
        -DCMAKE_SYSTEM_NAME=Darwin \
        -DCMAKE_SYSTEM_PROCESSOR="$cmake_proc" \
        -DCMAKE_OSX_ARCHITECTURES="$clang_arch" \
        -DCMAKE_OSX_SYSROOT="$sdk" \
        -DCMAKE_OSX_DEPLOYMENT_TARGET=11.0 \
        -DCMAKE_C_COMPILER="$CC" \
        -DCMAKE_CXX_COMPILER="$CXX" \
        -DCMAKE_AR="$AR" \
        -DCMAKE_RANLIB="$RANLIB" \
        -DCMAKE_C_FLAGS="$common_cflags -I$ROOT/Libraries/zlib" \
        -DCMAKE_CXX_FLAGS="$common_cxxflags" \
        -DCMAKE_SHARED_LINKER_FLAGS="$common_ldflags" \
        -DCMAKE_INSTALL_PREFIX="$stage" \
        -DCMAKE_INSTALL_NAME_DIR="/usr/lib" \
        -DCMAKE_MACOSX_RPATH=OFF \
        -DCMAKE_IGNORE_PREFIX_PATH="/opt/homebrew;/usr/local" \
        -DBUILD_SHARED_LIBS=ON \
        -Dtiff-tools=OFF -Dtiff-tests=OFF -Dtiff-contrib=OFF -Dtiff-docs=OFF -Dtiff-opengl=OFF \
        -Dcxx=OFF \
        -Dzlib=ON -DZLIB_INCLUDE_DIR="$ROOT/Libraries/zlib" -DZLIB_LIBRARY="$sysroot/usr/lib/libz.1.dylib" \
        -Djpeg=ON -DJPEG_INCLUDE_DIR="$sysroot/usr/include" -DJPEG_LIBRARY="$sysroot/usr/lib/libjpeg.a" \
        -Dwebp=ON -DWebP_INCLUDE_DIR="$sysroot/usr/include" -DWebP_LIBRARY="$sysroot/usr/lib/libwebp.7.dylib" \
        -Dlzma=OFF -Dzstd=OFF -Djbig=OFF -Dlerc=OFF -Dlibdeflate=OFF -Dold-jpeg=OFF
    cmake --build "$tiff_bld" -j "$NCPU"
    cmake --install "$tiff_bld"

    cp -a "$stage/lib"/libtiff*.dylib "$sysroot/usr/lib/"
    cp -f "$stage/include"/tiff*.h "$sysroot/usr/include/"
    fixup_dylib_ids "$sysroot/usr/lib" "$sysroot/usr/lib"/libtiff*.dylib
    cp -a "$sysroot/usr/lib"/libtiff*.dylib "$sdk/usr/lib/"
    cp -f "$stage/include"/tiff*.h "$sdk/usr/include/"

    # Verify all staged dylibs
    local avif_ver_dylib tiff_ver_dylib sharpyuv_ver_dylib webp_ver_dylib webpdemux_ver_dylib webpmux_ver_dylib
    avif_ver_dylib="$(basename "$(readlink "$sysroot/usr/lib/libavif.dylib" 2>/dev/null || echo libavif.16.dylib)")"
    tiff_ver_dylib="$(basename "$(readlink "$sysroot/usr/lib/libtiff.dylib" 2>/dev/null || echo libtiff.6.dylib)")"
    sharpyuv_ver_dylib="$(basename "$(readlink "$sysroot/usr/lib/libsharpyuv.dylib" 2>/dev/null || echo libsharpyuv.0.dylib)")"
    webp_ver_dylib="$(basename "$(readlink "$sysroot/usr/lib/libwebp.dylib" 2>/dev/null || echo libwebp.7.dylib)")"
    webpdemux_ver_dylib="$(basename "$(readlink "$sysroot/usr/lib/libwebpdemux.dylib" 2>/dev/null || echo libwebpdemux.2.dylib)")"
    webpmux_ver_dylib="$(basename "$(readlink "$sysroot/usr/lib/libwebpmux.dylib" 2>/dev/null || echo libwebpmux.3.dylib)")"

    verify_dylibs "$clang_arch" "$sysroot" \
        "$sharpyuv_ver_dylib" \
        "$webp_ver_dylib" \
        "$webpdemux_ver_dylib" \
        "$webpmux_ver_dylib" \
        "$avif_ver_dylib" \
        "$tiff_ver_dylib"

    echo "  libtinyexr.a: arch=[$("$EDEN_LIPO" -archs "$sysroot/usr/lib/libtinyexr.a")]"
    echo "  libjpeg.a:    arch=[$("$EDEN_LIPO" -archs "$sysroot/usr/lib/libjpeg.a")]"
}

stage_sdk_from_sysroot() {
    local arch="$1"
    unset EDEN_SYSROOT EDEN_SDKROOT
    eden_toolchain_init "$arch"
    local sysroot="$EDEN_SYSROOT"
    local sdk="$(resolve_arch_sdk "$arch")"
    [ -d "$sdk" ] || return 0
    mkdir -p "$sdk/usr/lib" "$sdk/usr/include"
    cp -a "$sysroot/usr/lib"/libsharpyuv*.dylib "$sysroot/usr/lib"/libwebp*.dylib \
        "$sysroot/usr/lib"/libavif*.dylib "$sysroot/usr/lib"/libtiff*.dylib "$sdk/usr/lib/"
    cp -f "$sysroot/usr/lib/libtinyexr.a" "$sysroot/usr/lib/libjpeg.a" "$sdk/usr/lib/"
    cp -a "$sysroot/usr/include/webp" "$sysroot/usr/include/avif" "$sdk/usr/include/"
    cp -f "$sysroot/usr/include/tinyexr.h" "$sysroot/usr/include/jpeglib.h" \
        "$sysroot/usr/include/jmorecfg.h" "$sysroot/usr/include/jerror.h" \
        "$sysroot/usr/include/jconfig.h" "$sysroot/usr/include"/tiff*.h "$sdk/usr/include/"
}

RECIPE=$(prebuilt_recipe_hash "@$ROOT/tools/build-imageio-codecs.sh" "@$ROOT/contrib/libwebp" "@$ROOT/contrib/libavif" "@$ROOT/contrib/tinyexr" "$LIBWEBP_VER" "$LIBAVIF_VER" "$TINYEXR_VER")
pkg_name() { prebuilt_pkg_name imageio-codecs "${LIBWEBP_VER}-${LIBAVIF_VER}-${TINYEXR_VER}" "$1" "$RECIPE"; }

prebuilt_restore_arches "$BUILD_ROOT" pkg_name $ARCHES
if [ -n "$PREBUILT_TODO" ]; then
    fetch_all_sources
fi
for arch in $PREBUILT_TODO; do
    build_arch "$arch"
    prebuilt_pack_paths "$(pkg_name "$arch")" "$BUILD_ROOT" \
        "sysroot-$arch/usr/lib/libsharpyuv*.dylib" \
        "sysroot-$arch/usr/lib/libwebp*.dylib" \
        "sysroot-$arch/usr/lib/libavif*.dylib" \
        "sysroot-$arch/usr/lib/libtiff*.dylib" \
        "sysroot-$arch/usr/lib/libtinyexr.a" \
        "sysroot-$arch/usr/lib/libjpeg.a" \
        "sysroot-$arch/usr/include/webp" \
        "sysroot-$arch/usr/include/avif" \
        "sysroot-$arch/usr/include/tinyexr.h" \
        "sysroot-$arch/usr/include/jpeglib.h" \
        "sysroot-$arch/usr/include/jmorecfg.h" \
        "sysroot-$arch/usr/include/jerror.h" \
        "sysroot-$arch/usr/include/jconfig.h" \
        "sysroot-$arch/usr/include/tiff*.h"
done
for arch in $ARCHES; do
    stage_sdk_from_sysroot "$arch"
done

echo "SUCCESS: P8-IMG-3 ImageIO codecs built and verified ($ARCH_ARG)."
