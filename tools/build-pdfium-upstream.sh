#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
# tools/build-pdfium-upstream.sh -- Dual-arch (arm64 + amd64) cross-build and
# staging script for upstream OpenJPEG 2.5.4 (BSD-2-Clause) and GN-free CMake
# PDFium (chromium/8206, BSD-3-Clause / Apache-2.0).
#
# Zero duplicate vendoring: links EdenOS's existing in-tree FreeType 2.14.3,
# libpng, libjpeg-turbo, zlib, ICU, LittleCMS 2, and newly staged OpenJPEG 2.5.4.
#
# Usage: tools/build-pdfium-upstream.sh [--arch arm64|amd64|both] [--clean] [--from-source]
set -euo pipefail
. "$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)/lib/toolchain-env.sh"

BREW_PREFIX=""
if command -v brew >/dev/null 2>&1; then
    BREW_PREFIX="$(brew --prefix 2>/dev/null || true)"
elif [ -x /opt/homebrew/bin/brew ]; then # probe
    BREW_PREFIX="$(/opt/homebrew/bin/brew --prefix 2>/dev/null || true)"
elif [ -x /usr/local/bin/brew ]; then # probe
    BREW_PREFIX="$(/usr/local/bin/brew --prefix 2>/dev/null || true)"
fi
export PATH="${BREW_PREFIX:+$BREW_PREFIX/bin:}/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin"

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd -P)
BUILD_ROOT=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
THIRD_PARTY="$BUILD_ROOT/third_party"
TARBALLS="$THIRD_PARTY/tarballs"
. "$ROOT/tools/lib/prebuilt-cache.sh"

TC="$BUILD_ROOT/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain"
[ -x "$TC/usr/bin/clang" ] || TC="$BUILD_ROOT/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain"
HOST_SDK=${HOST_SDK:-$(eden_find_sdk)}

OPENJPEG_VER="2.5.4"
OPENJPEG_URL="https://github.com/uclouvain/openjpeg/archive/refs/tags/v${OPENJPEG_VER}.tar.gz"
OPENJPEG_SRC="$THIRD_PARTY/openjpeg-${OPENJPEG_VER}"

PDFIUM_BRANCH="chromium/8206"
PDFIUM_SRC="$THIRD_PARTY/pdfium-src"

ABSEIL_REV="56722f9eb6f40fb1a140caffd36e8f1f61b57aaf"
DRAGONBOX_REV="beeeef91cf6fef89a4d4ba5e95d47ca64ccb3a44"
FAST_FLOAT_REV="42f254836ee416ffcf2f4e6576260003ac33d48c"
HIGHWAY_REV="2607d3b5b0113992fe84d3848859eae13b3b52c1"

ARCH_MODE="both"
CLEAN_BUILD=0

while [ $# -gt 0 ]; do
    case "$1" in
        --arch) shift; ARCH_MODE="$1" ;;
        --arch=*) ARCH_MODE="${1#--arch=}" ;;
        --clean) CLEAN_BUILD=1; EDEN_PREBUILT_FROM_SOURCE=1 ;;
        --from-source) EDEN_PREBUILT_FROM_SOURCE=1 ;;
        *) echo "Usage: $0 [--arch arm64|amd64|both] [--clean] [--from-source]" >&2; exit 2 ;;
    esac
    shift
done

case "$ARCH_MODE" in
    arm64) ARCHES="arm64" ;;
    amd64) ARCHES="amd64" ;;
    both)  ARCHES="arm64 amd64" ;;
    *) echo "FAIL: unsupported --arch '$ARCH_MODE'" >&2; exit 2 ;;
esac

fetch_pinned() {
    local dst="$1" url="$2" rev="$3"
    if [ -d "$dst/.git" ] && [ "$(git -C "$dst" rev-parse HEAD)" = "$rev" ]; then
        return 0
    fi
    rm -rf "$dst"
    mkdir -p "$dst"
    git -C "$dst" init -q
    git -C "$dst" remote add origin "$url"
    git -C "$dst" fetch --depth 1 origin "$rev"
    git -C "$dst" checkout -q FETCH_HEAD
}

fetch_sources() {
    mkdir -p "$TARBALLS"
    if [ ! -f "$TARBALLS/openjpeg-${OPENJPEG_VER}.tar.gz" ]; then
        echo "[fetch] Downloading OpenJPEG ${OPENJPEG_VER} (BSD-2-Clause)..."
        curl -fsSL -o "$TARBALLS/openjpeg-${OPENJPEG_VER}.tar.gz" "$OPENJPEG_URL"
    fi
    if [ ! -d "$OPENJPEG_SRC" ]; then
        tar -xzf "$TARBALLS/openjpeg-${OPENJPEG_VER}.tar.gz" -C "$THIRD_PARTY/"
    fi
    if [ ! -d "$PDFIUM_SRC/.git" ] || \
       [ "$(git -C "$PDFIUM_SRC" rev-parse --abbrev-ref HEAD)" != "$PDFIUM_BRANCH" ]; then
        echo "[fetch] Cloning PDFium ${PDFIUM_BRANCH} (BSD-3-Clause / Apache-2.0)..."
        rm -rf "$PDFIUM_SRC"
        git clone --depth 1 --branch "$PDFIUM_BRANCH" https://pdfium.googlesource.com/pdfium "$PDFIUM_SRC"
    fi
    fetch_pinned "$PDFIUM_SRC/third_party/abseil-cpp" \
        "https://chromium.googlesource.com/chromium/src/third_party/abseil-cpp.git" "$ABSEIL_REV"
    fetch_pinned "$PDFIUM_SRC/third_party/dragonbox/src" \
        "https://github.com/jk-jeon/dragonbox.git" "$DRAGONBOX_REV"
    fetch_pinned "$PDFIUM_SRC/third_party/fast_float/src" \
        "https://github.com/fastfloat/fast_float.git" "$FAST_FLOAT_REV"
    fetch_pinned "$PDFIUM_SRC/third_party/highway/src" \
        "https://github.com/google/highway.git" "$HIGHWAY_REV"
}

verify_binary_hygiene() {
    local arch="$1" want_arch="$2" lib="$3" want_id="$4"
    local got_arch got_id leaks
    got_arch=$(lipo -archs "$lib")
    if [ "$got_arch" != "$want_arch" ]; then
        echo "FAIL [$arch] $lib lipo -archs='$got_arch' expected='$want_arch'" >&2
        exit 1
    fi
    if [ -n "$want_id" ]; then
        got_id=$(otool -D "$lib" | tail -n 1 | tr -d ' \r')
        if [ "$got_id" != "$want_id" ]; then
            echo "FAIL [$arch] $lib otool -D='$got_id' expected='$want_id'" >&2
            exit 1
        fi
        leaks=$(otool -L "$lib" | tail -n +2 | grep -E '/opt/homebrew|/usr/local|/Users/' || true)
        if [ -n "$leaks" ]; then
            echo "FAIL [$arch] host leak in $lib:" >&2
            echo "$leaks" >&2
            exit 1
        fi
    fi
    # Assert zero GPL/AGPL symbols (Poppler/MuPDF/Ghostscript)
    if nm -gU "$lib" 2>/dev/null | grep -qiE '(_fz_|_pdf_open_document|_poppler_|_gsapi_)'; then
        echo "FAIL [$arch] unexpected GPL/AGPL symbol detected in $lib" >&2
        exit 1
    fi
    printf "  OK  [%s] %-42s arch=%s%s\n" "$arch" "$(basename "$lib")" "$got_arch" "${want_id:+ id=$want_id}"
}

build_arch() {
    local arch="$1"
    local clang_arch triple cpu_proc extra_flags sysroot sdk onyx_obj ninja_onyx_obj
    if [ "$arch" = "arm64" ]; then
        clang_arch="arm64"
        triple="aarch64-apple-darwin"
        cpu_proc="arm64"
        extra_flags=""
        sysroot="$BUILD_ROOT/sysroot-arm64"
        sdk="$BUILD_ROOT/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-arm64.sdk"
        onyx_obj="$BUILD_ROOT/out/arm64-obj$ROOT/Frameworks/Onyx2D"
        ninja_onyx_obj="$BUILD_ROOT/ninja-arm64/bmake-obj$ROOT/Frameworks/Onyx2D"
    else
        clang_arch="x86_64"
        triple="x86_64-apple-darwin"
        cpu_proc="x86_64"
        extra_flags="-mno-avx -mno-avx2"
        sysroot="$BUILD_ROOT/sysroot-amd64"
        sdk="$BUILD_ROOT/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-amd64.sdk"
        onyx_obj="$BUILD_ROOT/out/amd64-obj$ROOT/Frameworks/Onyx2D"
        ninja_onyx_obj="$BUILD_ROOT/ninja-x86_64/bmake-obj$ROOT/Frameworks/Onyx2D"
    fi

    if [ -n "${ONYX2D_OBJDIR:-}" ]; then
        onyx_obj="$ONYX2D_OBJDIR"
    elif [ ! -f "$onyx_obj/freetype/libfreetype.a" ] && [ -f "$ninja_onyx_obj/freetype/libfreetype.a" ]; then
        onyx_obj="$ninja_onyx_obj"
    fi
    if [ -L "$sdk" ] || [ ! -d "$sdk/usr/include" ]; then
        if [ "$arch" = "amd64" ]; then
            echo "FAIL [amd64]: amd64 SDK missing or symlinked at $sdk (refusing to fall back to arm64)" >&2
            exit 1
        fi
        sdk="$HOST_SDK"
    fi

    for req in "$onyx_obj/freetype/libfreetype.a" "$onyx_obj/jpeg/libjpeg.a" "$onyx_obj/png/libpng.a"; do
        if [ ! -f "$req" ]; then
            echo "FAIL [$arch] missing in-tree static lib $req (build Onyx2D deps first)" >&2
            exit 1
        fi
    done

    local cc_bin="$TC/usr/bin/clang"
    local cxx_bin="$TC/usr/bin/clang++"
    local ld_bin="$TC/usr/bin/ld64"
    if [ ! -x "$cc_bin" ]; then
        cc_bin="/usr/bin/clang"
        cxx_bin="/usr/bin/clang++"
        ld_bin="/usr/bin/ld"
    fi

    local common_flags="-arch ${clang_arch} --target=${triple} -isysroot ${sdk} -Wno-incompatible-sysroot -mmacosx-version-min=11.0 -O2 -fPIC ${extra_flags}"
    local ld_flags="-arch ${clang_arch} --target=${triple} -Wl,-syslibroot,${sysroot} -L${sysroot}/usr/lib -L${sysroot}/usr/lib/system -L${sdk}/usr/lib/system"
    if [ -x "$TC/usr/bin/ld64" ]; then
        ld_flags="${ld_flags} --ld-path=${ld_bin}"
    fi

    # ------------------------------------------------------------------
    # 1. Build & stage OpenJPEG 2.5.4 (BSD-2-Clause)
    # ------------------------------------------------------------------
    local opj_build="$THIRD_PARTY/openjpeg-build-${arch}"
    local opj_stage="$THIRD_PARTY/openjpeg-${arch}"
    if [ "$CLEAN_BUILD" -eq 1 ]; then rm -rf "$opj_build" "$opj_stage"; fi
    if [ -f "$opj_build/CMakeCache.txt" ] && \
       ! grep -qxF "CMAKE_HOME_DIRECTORY:INTERNAL=$ROOT/contrib/openjpeg" "$opj_build/CMakeCache.txt"; then
        rm -rf "$opj_build"
    fi
    mkdir -p "$opj_build" "$opj_stage/lib" "$opj_stage/include/openjpeg-2.5"

    local ccache_args=()
    if command -v ccache >/dev/null 2>&1; then
        ccache_args=(-DCMAKE_C_COMPILER_LAUNCHER=ccache -DCMAKE_CXX_COMPILER_LAUNCHER=ccache)
    fi

    echo "=== [$arch] Building OpenJPEG ${OPENJPEG_VER} (BSD-2-Clause) ==="
    cmake -G Ninja \
        -S "$ROOT/contrib/openjpeg" \
        -B "$opj_build" \
        -DOPENJPEG_SRC_DIR="$OPENJPEG_SRC" \
        -DCMAKE_SYSTEM_NAME=Darwin \
        -DCMAKE_SYSTEM_PROCESSOR="$cpu_proc" \
        -DCMAKE_OSX_ARCHITECTURES="$clang_arch" \
        -DCMAKE_C_COMPILER="$cc_bin" \
        "${ccache_args[@]}" \
        -DCMAKE_C_FLAGS="$common_flags" \
        -DCMAKE_SHARED_LINKER_FLAGS="$ld_flags" \
        -DCMAKE_INSTALL_NAME_DIR="/usr/lib" \
        -DCMAKE_BUILD_WITH_INSTALL_NAME_DIR=ON \
        -DCMAKE_POLICY_VERSION_MINIMUM=3.5
    cmake --build "$opj_build" -j 8

    local opj_dylib opj_static
    opj_dylib=$(find "$opj_build" -name "libopenjp2.2.5.4.dylib" -o -name "libopenjp2.7.dylib" | head -n 1)
    opj_static=$(find "$opj_build" -name "libopenjp2.a" | head -n 1)
    [ -n "$opj_dylib" ] && [ -n "$opj_static" ] || { echo "FAIL [$arch] OpenJPEG build outputs not found" >&2; exit 1; }

    cp -f "$opj_dylib" "$opj_stage/lib/libopenjp2.7.dylib"
    install_name_tool -id /usr/lib/libopenjp2.7.dylib "$opj_stage/lib/libopenjp2.7.dylib"
    ln -sfn libopenjp2.7.dylib "$opj_stage/lib/libopenjp2.dylib"
    cp -f "$opj_static" "$opj_stage/lib/libopenjp2.a"

    cp -f "$OPENJPEG_SRC/src/lib/openjp2/openjpeg.h" "$opj_stage/include/openjpeg-2.5/"
    cp -f "$opj_build/openjpeg/src/lib/openjp2/opj_config.h" "$opj_stage/include/openjpeg-2.5/"

    # Stage into sysroot
    mkdir -p "$sysroot/usr/lib" "$sysroot/usr/include/openjpeg-2.5"
    cp -f "$opj_stage/lib/libopenjp2.7.dylib" "$sysroot/usr/lib/libopenjp2.7.dylib"
    ln -sfn libopenjp2.7.dylib "$sysroot/usr/lib/libopenjp2.dylib"
    cp -f "$opj_stage/lib/libopenjp2.a" "$sysroot/usr/lib/libopenjp2.a"
    cp -f "$opj_stage/include/openjpeg-2.5/"*.h "$sysroot/usr/include/openjpeg-2.5/"

    verify_binary_hygiene "$arch" "$clang_arch" "$sysroot/usr/lib/libopenjp2.7.dylib" "/usr/lib/libopenjp2.7.dylib"
    verify_binary_hygiene "$arch" "$clang_arch" "$sysroot/usr/lib/libopenjp2.a" ""

    # ------------------------------------------------------------------
    # 2. Build & stage PDFium (GN-free CMake, BSD-3-Clause / Apache-2.0)
    # ------------------------------------------------------------------
    local pdf_build="$THIRD_PARTY/pdfium-build-${arch}"
    local pdf_stage="$THIRD_PARTY/pdfium-${arch}"
    if [ "$CLEAN_BUILD" -eq 1 ]; then rm -rf "$pdf_build" "$pdf_stage"; fi
    if [ -f "$pdf_build/CMakeCache.txt" ] && \
       ! grep -qxF "CMAKE_HOME_DIRECTORY:INTERNAL=$ROOT/contrib/pdfium" "$pdf_build/CMakeCache.txt"; then
        rm -rf "$pdf_build"
    fi
    mkdir -p "$pdf_build" "$pdf_stage/lib" "$pdf_stage/include/pdfium"

    echo "=== [$arch] Building PDFium ${PDFIUM_BRANCH} (GN-free CMake, V8=OFF, XFA=OFF, Skia=OFF) ==="
    cmake -G Ninja \
        -S "$ROOT/contrib/pdfium" \
        -B "$pdf_build" \
        -DPDFIUM_SRC_DIR="$PDFIUM_SRC" \
        -DEDEN_SYSROOT="$sysroot" \
        -DEDEN_REPO_ROOT="$ROOT" \
        -DEDEN_ONYX2D_OBJDIR="$onyx_obj" \
        -DPDF_ENABLE_V8=OFF \
        -DPDF_ENABLE_XFA=OFF \
        -DPDF_USE_SKIA=OFF \
        -DCMAKE_SYSTEM_NAME=Darwin \
        -DCMAKE_SYSTEM_PROCESSOR="$cpu_proc" \
        -DCMAKE_OSX_ARCHITECTURES="$clang_arch" \
        -DCMAKE_C_COMPILER="$cc_bin" \
        -DCMAKE_CXX_COMPILER="$cxx_bin" \
        "${ccache_args[@]}" \
        -DCMAKE_C_FLAGS="$common_flags" \
        -DCMAKE_CXX_FLAGS="$common_flags" \
        -DCMAKE_SHARED_LINKER_FLAGS="$ld_flags -Wl,-install_name,/usr/lib/libpdfium.dylib" \
        -DCMAKE_POLICY_VERSION_MINIMUM=3.5
    cmake --build "$pdf_build" -j 8

    cp -f "$pdf_build/libpdfium.dylib" "$pdf_stage/lib/libpdfium.dylib"
    install_name_tool -id /usr/lib/libpdfium.dylib "$pdf_stage/lib/libpdfium.dylib"
    cp -f "$pdf_build/libpdfium.a" "$pdf_stage/lib/libpdfium.a"
    cp -f "$PDFIUM_SRC/public/"*.h "$pdf_stage/include/pdfium/"
    mkdir -p "$pdf_stage/include/pdfium/cpp"
    cp -f "$PDFIUM_SRC/public/cpp/"*.h "$pdf_stage/include/pdfium/cpp/"

    # Stage into sysroot
    mkdir -p "$sysroot/usr/lib" "$sysroot/usr/include/pdfium/cpp"
    cp -f "$pdf_stage/lib/libpdfium.dylib" "$sysroot/usr/lib/libpdfium.dylib"
    cp -f "$pdf_stage/lib/libpdfium.a" "$sysroot/usr/lib/libpdfium.a"
    cp -f "$pdf_stage/include/pdfium/"*.h "$sysroot/usr/include/pdfium/"
    cp -f "$pdf_stage/include/pdfium/cpp/"*.h "$sysroot/usr/include/pdfium/cpp/"

    verify_binary_hygiene "$arch" "$clang_arch" "$sysroot/usr/lib/libpdfium.dylib" "/usr/lib/libpdfium.dylib"
    verify_binary_hygiene "$arch" "$clang_arch" "$sysroot/usr/lib/libpdfium.a" ""
}

TC_SRC="$ROOT/Developer/Default.xctoolchain"
RECIPE=$(prebuilt_recipe_hash "@$ROOT/tools/build-pdfium-upstream.sh" "@$ROOT/contrib/openjpeg" "@$ROOT/contrib/pdfium" \
    "@$ROOT/Frameworks/Onyx2D/freetype" "@$ROOT/BSD/lib/libpng" "@$ROOT/BSD/lib/libjpeg" "@$TC_SRC/llvm" "@$TC_SRC/cctools")
pkg_name() { prebuilt_pkg_name pdfium "${PDFIUM_BRANCH#chromium/}" "$1" "$RECIPE"; }

prebuilt_restore_arches "$BUILD_ROOT" pkg_name $ARCHES
[ -z "$PREBUILT_TODO" ] || fetch_sources
for a in $PREBUILT_TODO; do
    build_arch "$a"
    prebuilt_pack_paths "$(pkg_name "$a")" "$BUILD_ROOT" "third_party/openjpeg-$a" "third_party/pdfium-$a" \
        "sysroot-$a/usr/lib/libopenjp2*" "sysroot-$a/usr/lib/libpdfium*" \
        "sysroot-$a/usr/include/openjpeg-2.5" "sysroot-$a/usr/include/pdfium"
done

echo "PASS: build-pdfium-upstream.sh (${ARCH_MODE}) completed."
