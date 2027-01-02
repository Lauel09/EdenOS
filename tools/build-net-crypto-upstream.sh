#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
# build-net-crypto-upstream.sh -- Reproducible out-of-tree dual-arch (arm64 + amd64)
# builder for EdenOS's unified networking & cryptography upstream substrate:
#   - OpenSSL 3.5.10 LTS (Apache-2.0): libcrypto.3.dylib, libssl.3.dylib + .a + headers
#   - nghttp2 1.71.0 (MIT): libnghttp2.14.dylib + headers
#   - ngtcp2 1.26.0 (MIT): libngtcp2.16.dylib, libngtcp2_crypto_ossl.0.dylib + headers
#   - nghttp3 1.19.0 (MIT): libnghttp3.9.dylib + headers
#   - c-ares 1.34.9 (MIT): libcares.2.dylib + headers
#   - Mozilla CA Root Bundle cacert.pem (MPL-2.0): /etc/ssl/cert.pem + symlinks
#
# Usage: tools/build-net-crypto-upstream.sh [--arch arm64|amd64|both] [--clean]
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
BUILD_ROOT=$(CDPATH= cd -- "${BUILD_ROOT:-${EDEN_BUILD_DIR:-$ROOT/../build}}" && pwd -P)
. "$ROOT/tools/lib/prebuilt-cache.sh"
THIRD_PARTY="$BUILD_ROOT/third_party"
TARBALL_DIR="$THIRD_PARTY/tarballs"
HOST_SDK=${HOST_SDK:-$(eden_find_sdk)}
JOBS=${JOBS:-$(sysctl -n hw.ncpu 2>/dev/null || echo 8)}

OPENSSL_VER="${OPENSSL_VER:-3.5.10}"
NGHTTP2_VER="${NGHTTP2_VER:-1.71.0}"
NGTCP2_VER="${NGTCP2_VER:-1.26.0}"
NGHTTP3_VER="${NGHTTP3_VER:-1.19.0}"
CARES_VER="${CARES_VER:-1.34.9}"

OPENSSL_TARBALL="$TARBALL_DIR/openssl-${OPENSSL_VER}.tar.gz"
NGHTTP2_TARBALL="$TARBALL_DIR/nghttp2-${NGHTTP2_VER}.tar.gz"
NGTCP2_TARBALL="$TARBALL_DIR/ngtcp2-${NGTCP2_VER}.tar.gz"
NGHTTP3_TARBALL="$TARBALL_DIR/nghttp3-${NGHTTP3_VER}.tar.gz"
CARES_TARBALL="$TARBALL_DIR/c-ares-${CARES_VER}.tar.gz"
CACERT_FILE="$TARBALL_DIR/cacert.pem"

OPENSSL_SRC="$THIRD_PARTY/openssl-${OPENSSL_VER}"
NGHTTP2_SRC="$THIRD_PARTY/nghttp2-${NGHTTP2_VER}"
NGTCP2_SRC="$THIRD_PARTY/ngtcp2-${NGTCP2_VER}"
NGHTTP3_SRC="$THIRD_PARTY/nghttp3-${NGHTTP3_VER}"
CARES_SRC="$THIRD_PARTY/c-ares-${CARES_VER}"

ARCH_MODE="both"
CLEAN_BUILD=0
ONLY_COMP="all"

while [ $# -gt 0 ]; do
    case "$1" in
        --arch)
            shift
            [ $# -gt 0 ] || { echo "usage: $0 [--arch arm64|amd64|both] [--only all|cacert|openssl|nghttp2|nghttp3|ngtcp2|cares] [--clean]" >&2; exit 2; }
            ARCH_MODE="$1"
            ;;
        --arch=*)
            ARCH_MODE="${1#--arch=}"
            ;;
        --only)
            shift
            [ $# -gt 0 ] || { echo "usage: $0 [--arch arm64|amd64|both] [--only all|cacert|openssl|nghttp2|nghttp3|ngtcp2|cares] [--clean]" >&2; exit 2; }
            ONLY_COMP="$1"
            ;;
        --only=*)
            ONLY_COMP="${1#--only=}"
            ;;
        --from-source)
            EDEN_PREBUILT_FROM_SOURCE=1
            ;;
        --clean)
            CLEAN_BUILD=1
            EDEN_PREBUILT_FROM_SOURCE=1
            ;;
        *)
            echo "usage: $0 [--arch arm64|amd64|both] [--only all|cacert|openssl|nghttp2|nghttp3|ngtcp2|cares] [--from-source] [--clean]" >&2
            exit 2
            ;;
    esac
    shift
done

case "$ARCH_MODE" in
    arm64|amd64|both) ;;
    *) echo "FAIL: unsupported --arch '$ARCH_MODE' (expected arm64|amd64|both)" >&2; exit 2 ;;
esac

eden_sdk_for_arch() {
    local arch="$1"
    if [ "$arch" = "amd64" ]; then
        if [ -n "${EDEN_SDKROOT:-}" ] && [ "$ARCH_MODE" != "both" ]; then
            printf '%s\n' "$EDEN_SDKROOT"
        else
            printf '%s\n' "$BUILD_ROOT/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-amd64.sdk"
        fi
    elif [ -n "${EDEN_SDKROOT:-}" ] && [ "$ARCH_MODE" != "both" ]; then
        printf '%s\n' "$EDEN_SDKROOT"
    else
        printf '%s\n' "$BUILD_ROOT/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS.sdk"
    fi
}

case "$ARCH_MODE" in
    amd64|both)
        EDEN_SDK=$(eden_sdk_for_arch amd64)
        if [ -L "$EDEN_SDK" ] || [ ! -d "$EDEN_SDK/usr/include" ]; then
            echo "FAIL: amd64 SDK missing or symlinked at $EDEN_SDK (refusing to fall back to arm64)" >&2
            exit 1
        fi
        ;;
esac

fetch_sources() {
    mkdir -p "$TARBALL_DIR"

    if [ ! -f "$OPENSSL_TARBALL" ]; then
        echo "[fetch] Downloading OpenSSL ${OPENSSL_VER} LTS (Apache-2.0)..."
        curl -4 -fL --retry 3 -o "$OPENSSL_TARBALL" \
            "https://github.com/openssl/openssl/releases/download/openssl-${OPENSSL_VER}/openssl-${OPENSSL_VER}.tar.gz"
    fi
    if [ ! -f "$NGHTTP2_TARBALL" ]; then
        echo "[fetch] Downloading nghttp2 ${NGHTTP2_VER} (MIT)..."
        curl -4 -fL --retry 3 -o "$NGHTTP2_TARBALL" \
            "https://github.com/nghttp2/nghttp2/releases/download/v${NGHTTP2_VER}/nghttp2-${NGHTTP2_VER}.tar.gz"
    fi
    if [ ! -f "$NGTCP2_TARBALL" ]; then
        echo "[fetch] Downloading ngtcp2 ${NGTCP2_VER} (MIT)..."
        curl -4 -fL --retry 3 -o "$NGTCP2_TARBALL" \
            "https://github.com/ngtcp2/ngtcp2/releases/download/v${NGTCP2_VER}/ngtcp2-${NGTCP2_VER}.tar.gz"
    fi
    if [ ! -f "$NGHTTP3_TARBALL" ]; then
        echo "[fetch] Downloading nghttp3 ${NGHTTP3_VER} (MIT)..."
        curl -4 -fL --retry 3 -o "$NGHTTP3_TARBALL" \
            "https://github.com/ngtcp2/nghttp3/releases/download/v${NGHTTP3_VER}/nghttp3-${NGHTTP3_VER}.tar.gz"
    fi
    if [ ! -f "$CARES_TARBALL" ]; then
        echo "[fetch] Downloading c-ares ${CARES_VER} (MIT)..."
        curl -4 -fL --retry 3 -o "$CARES_TARBALL" \
            "https://github.com/c-ares/c-ares/releases/download/v${CARES_VER}/c-ares-${CARES_VER}.tar.gz"
    fi
    if [ ! -f "$CACERT_FILE" ]; then
        echo "[fetch] Downloading Mozilla CA Root Bundle cacert.pem (MPL-2.0)..."
        curl -4 -fL --retry 3 -o "$CACERT_FILE" "https://curl.se/ca/cacert.pem"
    fi

    if [ ! -f "$OPENSSL_SRC/Configure" ]; then
        echo "[extract] OpenSSL ${OPENSSL_VER} -> $OPENSSL_SRC"
        rm -rf "$OPENSSL_SRC" && mkdir -p "$OPENSSL_SRC"
        tar -xzf "$OPENSSL_TARBALL" -C "$OPENSSL_SRC" --strip-components=1
    fi
    if [ ! -f "$NGHTTP2_SRC/CMakeLists.txt" ]; then
        echo "[extract] nghttp2 ${NGHTTP2_VER} -> $NGHTTP2_SRC"
        rm -rf "$NGHTTP2_SRC" && mkdir -p "$NGHTTP2_SRC"
        tar -xzf "$NGHTTP2_TARBALL" -C "$NGHTTP2_SRC" --strip-components=1
    fi
    if [ ! -f "$NGTCP2_SRC/CMakeLists.txt" ]; then
        echo "[extract] ngtcp2 ${NGTCP2_VER} -> $NGTCP2_SRC"
        rm -rf "$NGTCP2_SRC" && mkdir -p "$NGTCP2_SRC"
        tar -xzf "$NGTCP2_TARBALL" -C "$NGTCP2_SRC" --strip-components=1
    fi
    if [ ! -f "$NGHTTP3_SRC/CMakeLists.txt" ]; then
        echo "[extract] nghttp3 ${NGHTTP3_VER} -> $NGHTTP3_SRC"
        rm -rf "$NGHTTP3_SRC" && mkdir -p "$NGHTTP3_SRC"
        tar -xzf "$NGHTTP3_TARBALL" -C "$NGHTTP3_SRC" --strip-components=1
    fi
    if [ ! -f "$CARES_SRC/CMakeLists.txt" ]; then
        echo "[extract] c-ares ${CARES_VER} -> $CARES_SRC"
        rm -rf "$CARES_SRC" && mkdir -p "$CARES_SRC"
        tar -xzf "$CARES_TARBALL" -C "$CARES_SRC" --strip-components=1
    fi
}

verify_staged_dylib() {
    local dylib="$1"
    local expect_arch="$2"
    local expect_id="$3"
    local sysroot="$4"

    local got_arch got_id deps dep
    got_arch=$(lipo -archs "$dylib")
    if [ "$got_arch" != "$expect_arch" ]; then
        echo "FAIL: $dylib lipo -archs=$got_arch (expected $expect_arch)" >&2
        exit 1
    fi
    got_id=$(otool -D "$dylib" | tail -n 1)
    if [ "$got_id" != "$expect_id" ]; then
        echo "FAIL: $dylib install_name=$got_id (expected $expect_id)" >&2
        exit 1
    fi
    deps=$(otool -L "$dylib" | tail -n +3 | awk '{print $1}')
    for dep in $deps; do
        case "$dep" in
            /opt/homebrew/*|/usr/local/*|/Users/*|@rpath/*|@loader_path/*)
                echo "FAIL: $dylib links forbidden path $dep" >&2
                exit 1
                ;;
        esac
        # On a clean sysroot libSystem is built after these libraries.
        if [ "$dep" != /usr/lib/libSystem.B.dylib ] && [ ! -e "$sysroot$dep" ]; then
            echo "FAIL: $dylib links $dep which is missing from $sysroot" >&2
            exit 1
        fi
    done
    local verify_arch="$expect_arch"
    [ "$verify_arch" = "x86_64" ] && verify_arch="amd64"
    sh "$ROOT/tools/fleet/verify-bin.sh" "$verify_arch" "$dylib"
    printf "  OK  %-38s arch=%-6s id=%s deps=[%s]\n" \
        "${dylib#$sysroot}" "$got_arch" "$got_id" "$(echo "$deps" | tr '\n' ' ' | sed 's/ $//')"
}

rewrite_dylib_deps() {
    local dylib="$1"
    local new_id="$2"
    install_name_tool -id "$new_id" "$dylib"
    local deps dep base
    deps=$(otool -L "$dylib" | tail -n +3 | awk '{print $1}')
    for dep in $deps; do
        case "$dep" in
            /usr/lib/libSystem.B.dylib|/usr/lib/libz.1.dylib|/usr/lib/libc++*)
                ;;
            */libcrypto.3.dylib|@rpath/libcrypto.3.dylib)
                install_name_tool -change "$dep" /usr/lib/libcrypto.3.dylib "$dylib"
                ;;
            */libssl.3.dylib|@rpath/libssl.3.dylib)
                install_name_tool -change "$dep" /usr/lib/libssl.3.dylib "$dylib"
                ;;
            */libngtcp2.*.dylib|@rpath/libngtcp2.*.dylib)
                base=$(basename "$dep")
                install_name_tool -change "$dep" "/usr/lib/$base" "$dylib"
                ;;
            */libnghttp2.*.dylib|@rpath/libnghttp2.*.dylib)
                base=$(basename "$dep")
                install_name_tool -change "$dep" "/usr/lib/$base" "$dylib"
                ;;
            */libnghttp3.*.dylib|@rpath/libnghttp3.*.dylib)
                base=$(basename "$dep")
                install_name_tool -change "$dep" "/usr/lib/$base" "$dylib"
                ;;
            */libcares.*.dylib|@rpath/libcares.*.dylib)
                base=$(basename "$dep")
                install_name_tool -change "$dep" "/usr/lib/$base" "$dylib"
                ;;
        esac
    done
}

stage_cacert_arch() {
    local arch="$1"
    local sysroot="$BUILD_ROOT/sysroot-$arch"
    mkdir -p "$sysroot/etc/ssl/certs" "$sysroot/System/Library/OpenSSL"
    install -m 0644 "$CACERT_FILE" "$sysroot/etc/ssl/cert.pem"
    ln -sf /etc/ssl/cert.pem "$sysroot/System/Library/OpenSSL/cert.pem"
    ln -sf /etc/ssl/cert.pem "$sysroot/etc/ssl/certs/ca-certificates.crt"
    echo "  OK  [$arch] /etc/ssl/cert.pem ($(wc -c < "$sysroot/etc/ssl/cert.pem" | tr -d ' ') bytes) + symlinks"
}

build_openssl_arch() {
    local arch="$1"
    local eden_sdk
    eden_sdk=$(eden_sdk_for_arch "$arch")
    local clang_arch="$arch"
    local ssl_target="darwin64-arm64-cc"
    local min_ver="11.0"
    local arch_cflags=""
    local ssl_extra_opts=""
    if [ "$arch" = "amd64" ]; then
        clang_arch="x86_64"
        ssl_target="darwin64-x86_64-cc"
        min_ver="10.15"
        arch_cflags="-march=penryn -mno-avx -mno-avx2 -mno-fma"
        ssl_extra_opts="no-asm"
    fi

    local sysroot="$BUILD_ROOT/sysroot-$arch"
    local build_dir="$THIRD_PARTY/openssl-${OPENSSL_VER}-build-$arch"
    local stage_dir="$THIRD_PARTY/openssl-${OPENSSL_VER}-stage-$arch"

    if [ "$CLEAN_BUILD" -eq 1 ]; then
        rm -rf "$build_dir" "$stage_dir"
    fi
    rm -rf "$stage_dir"
    mkdir -p "$build_dir" "$stage_dir"

    echo "[openssl-$arch] Building shared + static OpenSSL ${OPENSSL_VER} LTS ($ssl_target)..."
    (
        cd "$build_dir"
        if [ ! -f Makefile ] || [ "$CLEAN_BUILD" -eq 1 ] || { [ "$arch" = "amd64" ] && ! grep -q 'OPENSSL_NO_ASM' Makefile 2>/dev/null; }; then
            CC="/usr/bin/clang" \
            CFLAGS="-arch $clang_arch -mmacosx-version-min=$min_ver -isysroot $HOST_SDK -O2 -fno-common $arch_cflags" \
            LDFLAGS="-arch $clang_arch -mmacosx-version-min=$min_ver -isysroot $HOST_SDK -Wl,-syslibroot,$sysroot -L$sysroot/usr/lib -L$sysroot/usr/lib/system" \
            perl "$OPENSSL_SRC/Configure" "$ssl_target" \
                shared no-tests no-dso no-async no-engine no-legacy $ssl_extra_opts \
                --prefix=/usr \
                --libdir=lib \
                --openssldir=/etc/ssl
        fi
        make -j"$JOBS" build_libs
        make DESTDIR="$stage_dir" install_dev
    )

    mkdir -p "$sysroot/usr/lib/pkgconfig" "$sysroot/usr/include"
    install -m 0755 "$stage_dir/usr/lib/libcrypto.3.dylib" "$sysroot/usr/lib/libcrypto.3.dylib"
    install -m 0755 "$stage_dir/usr/lib/libssl.3.dylib" "$sysroot/usr/lib/libssl.3.dylib"
    install -m 0644 "$stage_dir/usr/lib/libcrypto.a" "$sysroot/usr/lib/libcrypto.a"
    install -m 0644 "$stage_dir/usr/lib/libssl.a" "$sysroot/usr/lib/libssl.a"
    ln -sf libcrypto.3.dylib "$sysroot/usr/lib/libcrypto.dylib"
    ln -sf libssl.3.dylib "$sysroot/usr/lib/libssl.dylib"

    rewrite_dylib_deps "$sysroot/usr/lib/libcrypto.3.dylib" "/usr/lib/libcrypto.3.dylib"
    rewrite_dylib_deps "$sysroot/usr/lib/libssl.3.dylib" "/usr/lib/libssl.3.dylib"

    rm -rf "$sysroot/usr/include/openssl"
    cp -Rf "$stage_dir/usr/include/openssl" "$sysroot/usr/include/openssl"
    cp -f "$stage_dir/usr/lib/pkgconfig/"*.pc "$sysroot/usr/lib/pkgconfig/"

    if [ -d "$eden_sdk/usr/include" ]; then
        rm -rf "$eden_sdk/usr/include/openssl"
        cp -Rf "$stage_dir/usr/include/openssl" "$eden_sdk/usr/include/openssl"
    fi

    verify_staged_dylib "$sysroot/usr/lib/libcrypto.3.dylib" "$clang_arch" "/usr/lib/libcrypto.3.dylib" "$sysroot"
    verify_staged_dylib "$sysroot/usr/lib/libssl.3.dylib" "$clang_arch" "/usr/lib/libssl.3.dylib" "$sysroot"
}

build_cmake_lib_arch() {
    local name="$1"
    local src_dir="$2"
    local arch="$3"
    shift 3
    local extra_cmake_args=("$@")

    local clang_arch="$arch"
    local min_ver="11.0"
    local arch_cflags=""
    if [ "$arch" = "amd64" ]; then
        clang_arch="x86_64"
        min_ver="10.15"
        arch_cflags="-march=penryn -mno-avx -mno-avx2 -mno-fma"
    fi

    local sysroot="$BUILD_ROOT/sysroot-$arch"
    local build_dir="$THIRD_PARTY/${name}-build-$arch"
    local stage_dir="$THIRD_PARTY/${name}-stage-$arch"

    if [ "$CLEAN_BUILD" -eq 1 ]; then
        rm -rf "$build_dir"
    fi
    local brew_prefix="${HOMEBREW_PREFIX:-$(brew --prefix 2>/dev/null || true)}"
    if [ -n "$brew_prefix" ] && [ -f "$build_dir/CMakeCache.txt" ] && grep -qF "$brew_prefix" "$build_dir/CMakeCache.txt"; then
        rm -rf "$build_dir"
    fi
    rm -rf "$stage_dir"
    mkdir -p "$build_dir" "$stage_dir"

    local ccache_args=()
    if command -v ccache >/dev/null 2>&1; then
        ccache_args=(-DCMAKE_C_COMPILER_LAUNCHER=ccache -DCMAKE_CXX_COMPILER_LAUNCHER=ccache)
    fi
    local ignore_args=()
    if [ -n "$brew_prefix" ]; then
        ignore_args=(-DCMAKE_IGNORE_PREFIX_PATH="$brew_prefix")
    fi

    echo "[${name}-${arch}] Configuring & building with CMake + Ninja..."
    cmake -S "$src_dir" -B "$build_dir" -G Ninja \
        -DCMAKE_SYSTEM_NAME=Darwin \
        -DCMAKE_OSX_ARCHITECTURES="$clang_arch" \
        -DCMAKE_OSX_DEPLOYMENT_TARGET="$min_ver" \
        -DCMAKE_OSX_SYSROOT="$HOST_SDK" \
        -DCMAKE_C_COMPILER=/usr/bin/clang \
        -DCMAKE_CXX_COMPILER=/usr/bin/clang++ \
        "${ccache_args[@]}" \
        -DCMAKE_C_FLAGS="$arch_cflags" \
        -DCMAKE_CXX_FLAGS="$arch_cflags" \
        -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_INSTALL_PREFIX=/usr \
        -DCMAKE_INSTALL_LIBDIR=lib \
        -DCMAKE_INSTALL_NAME_DIR=/usr/lib \
        -DCMAKE_MACOSX_RPATH=OFF \
        -DCMAKE_SHARED_LINKER_FLAGS="-Wl,-syslibroot,$sysroot -L$sysroot/usr/lib -L$sysroot/usr/lib/system" \
        -DCMAKE_EXE_LINKER_FLAGS="-Wl,-syslibroot,$sysroot -L$sysroot/usr/lib -L$sysroot/usr/lib/system" \
        -DCMAKE_PREFIX_PATH="$sysroot/usr" \
        -DCMAKE_FIND_ROOT_PATH="$sysroot" \
        -DCMAKE_FIND_ROOT_PATH_MODE_LIBRARY=ONLY \
        -DCMAKE_FIND_ROOT_PATH_MODE_INCLUDE=ONLY \
        -DCMAKE_FIND_ROOT_PATH_MODE_PACKAGE=ONLY \
        "${ignore_args[@]}" \
        "${extra_cmake_args[@]}"

    cmake --build "$build_dir" --parallel "$JOBS"
    DESTDIR="$stage_dir" cmake --install "$build_dir"
}

stage_cmake_outputs() {
    local name="$1"
    local arch="$2"
    local eden_sdk
    eden_sdk=$(eden_sdk_for_arch "$arch")
    local clang_arch="$arch"
    [ "$arch" = "amd64" ] && clang_arch="x86_64"
    local sysroot="$BUILD_ROOT/sysroot-$arch"
    local stage_dir="$THIRD_PARTY/${name}-stage-$arch"

    mkdir -p "$sysroot/usr/lib/pkgconfig" "$sysroot/usr/include"

    # Copy headers
    if [ -d "$stage_dir/usr/include" ]; then
        cp -Rf "$stage_dir/usr/include/"* "$sysroot/usr/include/"
        if [ -d "$eden_sdk/usr/include" ]; then
            cp -Rf "$stage_dir/usr/include/"* "$eden_sdk/usr/include/"
        fi
    fi

    # Copy pkg-config files
    if [ -d "$stage_dir/usr/lib/pkgconfig" ]; then
        cp -f "$stage_dir/usr/lib/pkgconfig/"*.pc "$sysroot/usr/lib/pkgconfig/" 2>/dev/null || true
    fi

    # Copy static archives if any
    for a in "$stage_dir/usr/lib/"*.a; do
        [ -f "$a" ] || continue
        install -m 0644 "$a" "$sysroot/usr/lib/$(basename "$a")"
    done

    # Copy real dylibs first, fix install_name, then recreate symlinks
    local f base
    for f in "$stage_dir/usr/lib/"*.dylib; do
        [ -e "$f" ] || continue
        if [ ! -L "$f" ]; then
            base=$(basename "$f")
            install -m 0755 "$f" "$sysroot/usr/lib/$base"
        fi
    done
    for f in "$stage_dir/usr/lib/"*.dylib; do
        [ -L "$f" ] || continue
        base=$(basename "$f")
        local target
        target=$(readlink "$f")
        ln -sf "$target" "$sysroot/usr/lib/$base"
    done

    # Normalize install_name to the SOVERSION symlink name (e.g. libnghttp2.14.dylib) if present
    for f in "$stage_dir/usr/lib/"*.dylib; do
        [ -e "$f" ] || continue
        [ -L "$f" ] && continue
        base=$(basename "$f")
        local id_name
        id_name=$(otool -D "$sysroot/usr/lib/$base" | tail -n 1)
        id_name="/usr/lib/$(basename "$id_name")"
        rewrite_dylib_deps "$sysroot/usr/lib/$base" "$id_name"
        verify_staged_dylib "$sysroot/usr/lib/$base" "$clang_arch" "$id_name" "$sysroot"
    done
}

build_all_for_arch() {
    local arch="$1"
    local sysroot="$BUILD_ROOT/sysroot-$arch"
    [ -d "$sysroot/usr/lib" ] || { echo "FAIL: missing sysroot $sysroot" >&2; exit 1; }

    echo "================================================================"
    echo "=== Building Net/Crypto Upstream Substrate for $arch ==="
    echo "================================================================"

    if [ "$ONLY_COMP" = "all" ] || [ "$ONLY_COMP" = "cacert" ]; then
        stage_cacert_arch "$arch"
    fi
    if [ "$ONLY_COMP" = "all" ] || [ "$ONLY_COMP" = "openssl" ]; then
        build_openssl_arch "$arch"
    fi

    if [ "$ONLY_COMP" = "all" ] || [ "$ONLY_COMP" = "nghttp2" ]; then
        build_cmake_lib_arch "nghttp2-${NGHTTP2_VER}" "$NGHTTP2_SRC" "$arch" \
            -DBUILD_SHARED_LIBS=ON \
            -DBUILD_STATIC_LIBS=ON \
            -DBUILD_TESTING=OFF \
            -DENABLE_LIB_ONLY=ON \
            -DENABLE_DOC=OFF
        stage_cmake_outputs "nghttp2-${NGHTTP2_VER}" "$arch"
    fi

    if [ "$ONLY_COMP" = "all" ] || [ "$ONLY_COMP" = "nghttp3" ]; then
        build_cmake_lib_arch "nghttp3-${NGHTTP3_VER}" "$NGHTTP3_SRC" "$arch" \
            -DBUILD_SHARED_LIBS=ON \
            -DENABLE_LIB_ONLY=ON \
            -DENABLE_STATIC_LIB=ON \
            -DENABLE_SHARED_LIB=ON \
            -DBUILD_TESTING=OFF
        stage_cmake_outputs "nghttp3-${NGHTTP3_VER}" "$arch"
    fi

    if [ "$ONLY_COMP" = "all" ] || [ "$ONLY_COMP" = "ngtcp2" ]; then
        build_cmake_lib_arch "ngtcp2-${NGTCP2_VER}" "$NGTCP2_SRC" "$arch" \
            -DBUILD_SHARED_LIBS=ON \
            -DENABLE_LIB_ONLY=ON \
            -DENABLE_STATIC_LIB=ON \
            -DENABLE_SHARED_LIB=ON \
            -DENABLE_OPENSSL=ON \
            -DOPENSSL_ROOT_DIR="$sysroot/usr" \
            -DOPENSSL_INCLUDE_DIR="$sysroot/usr/include" \
            -DOPENSSL_CRYPTO_LIBRARY="$sysroot/usr/lib/libcrypto.3.dylib" \
            -DOPENSSL_SSL_LIBRARY="$sysroot/usr/lib/libssl.3.dylib" \
            -DBUILD_TESTING=OFF
        stage_cmake_outputs "ngtcp2-${NGTCP2_VER}" "$arch"
    fi

    if [ "$ONLY_COMP" = "all" ] || [ "$ONLY_COMP" = "cares" ]; then
        build_cmake_lib_arch "c-ares-${CARES_VER}" "$CARES_SRC" "$arch" \
            -DCARES_SHARED=ON \
            -DCARES_STATIC=ON \
            -DCARES_BUILD_TOOLS=OFF \
            -DCARES_BUILD_TESTS=OFF \
            -DCARES_BUILD_CONTAINER_TESTS=OFF
        stage_cmake_outputs "c-ares-${CARES_VER}" "$arch"
    fi
}

pack_stage_for_arch() {
    local arch="$1"
    local sysroot="$BUILD_ROOT/sysroot-$arch"
    local pb_stage="$BUILD_ROOT/net-crypto-upstream-$arch/stage"
    rm -rf "$pb_stage"
    mkdir -p "$pb_stage/etc/ssl" "$pb_stage/usr/lib/pkgconfig" "$pb_stage/usr/include"
    cp -f "$sysroot/etc/ssl/cert.pem" "$pb_stage/etc/ssl/cert.pem"
    cp -Rf "$sysroot/usr/include/openssl" "$pb_stage/usr/include/"
    for d in nghttp2 nghttp3 ngtcp2; do
        [ -d "$sysroot/usr/include/$d" ] && cp -Rf "$sysroot/usr/include/$d" "$pb_stage/usr/include/"
    done
    for h in "$sysroot/usr/include/"ares*.h; do
        [ -f "$h" ] && cp -f "$h" "$pb_stage/usr/include/"
    done
    for f in "$sysroot/usr/lib/"libcrypto* "$sysroot/usr/lib/"libssl* "$sysroot/usr/lib/"libnghttp2* "$sysroot/usr/lib/"libnghttp3* "$sysroot/usr/lib/"libngtcp2* "$sysroot/usr/lib/"libcares*; do
        [ -e "$f" ] || [ -L "$f" ] || continue
        cp -RP "$f" "$pb_stage/usr/lib/"
    done
    for pc in libcrypto.pc libssl.pc openssl.pc libnghttp2.pc libnghttp3.pc libngtcp2.pc libngtcp2_crypto_ossl.pc libcares.pc; do
        [ -f "$sysroot/usr/lib/pkgconfig/$pc" ] && cp -f "$sysroot/usr/lib/pkgconfig/$pc" "$pb_stage/usr/lib/pkgconfig/"
    done
    prebuilt_pack_paths "$(pkg_name "$arch")" "$BUILD_ROOT" "net-crypto-upstream-$arch/stage"
}

stage_from_prebuilt_arch() {
    local arch="$1"
    local eden_sdk
    eden_sdk=$(eden_sdk_for_arch "$arch")
    local sysroot="$BUILD_ROOT/sysroot-$arch"
    local pb_stage="$BUILD_ROOT/net-crypto-upstream-$arch/stage"
    [ -d "$sysroot/usr/lib" ] || { echo "FAIL: missing sysroot $sysroot" >&2; exit 1; }
    mkdir -p "$sysroot/etc/ssl/certs" "$sysroot/System/Library/OpenSSL" "$sysroot/usr/lib/pkgconfig" "$sysroot/usr/include"
    install -m 0644 "$pb_stage/etc/ssl/cert.pem" "$sysroot/etc/ssl/cert.pem"
    ln -sf /etc/ssl/cert.pem "$sysroot/System/Library/OpenSSL/cert.pem"
    ln -sf /etc/ssl/cert.pem "$sysroot/etc/ssl/certs/ca-certificates.crt"
    cp -RP "$pb_stage/usr/lib/"* "$sysroot/usr/lib/"
    cp -Rf "$pb_stage/usr/include/"* "$sysroot/usr/include/"
    if [ -d "$eden_sdk/usr/include" ]; then
        cp -Rf "$pb_stage/usr/include/"* "$eden_sdk/usr/include/"
    fi
    echo "  OK  [$arch] staged net-crypto-upstream from prebuilt cache"
}

case "$ARCH_MODE" in
    arm64|amd64) ARCHES="$ARCH_MODE" ;;
    both)        ARCHES="arm64 amd64" ;;
esac

if [ "$ONLY_COMP" = "all" ]; then
    RECIPE=$(prebuilt_recipe_hash "@$ROOT/tools/build-net-crypto-upstream.sh" "openssl-$OPENSSL_VER" "nghttp2-$NGHTTP2_VER" "ngtcp2-$NGTCP2_VER" "nghttp3-$NGHTTP3_VER" "cares-$CARES_VER")
    pkg_name() { prebuilt_pkg_name net-crypto-upstream "$OPENSSL_VER" "$1" "$RECIPE"; }
    prebuilt_restore_arches "$BUILD_ROOT" pkg_name $ARCHES
    if [ -n "$PREBUILT_TODO" ]; then
        fetch_sources
    fi
    for arch in $ARCHES; do
        case " $PREBUILT_TODO " in
            *" $arch "*)
                build_all_for_arch "$arch"
                pack_stage_for_arch "$arch"
                ;;
            *)
                stage_from_prebuilt_arch "$arch"
                ;;
        esac
    done
else
    fetch_sources
    for arch in $ARCHES; do
        build_all_for_arch "$arch"
    done
fi

echo "=== build-net-crypto-upstream.sh DONE (arch=$ARCH_MODE) ==="
