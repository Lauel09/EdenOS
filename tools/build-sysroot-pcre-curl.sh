#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
# build-sysroot-pcre-curl.sh -- Reproducible out-of-tree dual-arch (arm64 + amd64)
# builder for upstream PCRE 8.45 (BSD-3-Clause) and curl 8.7.1 (curl/MIT license,
# linked statically with Apache-2.0 OpenSSL 3.x + sysroot libz.1.dylib).
#
# Stages:
#   ../build/sysroot-<arch>/usr/lib/libpcre.0.dylib
#   ../build/sysroot-<arch>/usr/lib/libcurl.4.dylib
#
# Usage: tools/build-sysroot-pcre-curl.sh [--arch arm64|amd64|both] [--clean]
set -euo pipefail

export PATH="/opt/homebrew/bin:/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin"

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd -P)
BUILD_ROOT=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
THIRD_PARTY="$BUILD_ROOT/third_party"
TARBALL_DIR="$THIRD_PARTY/tarballs"
HOST_SDK=${HOST_SDK:-$(xcrun --show-sdk-path)}
JOBS=${JOBS:-$(sysctl -n hw.ncpu 2>/dev/null || echo 8)}

PCRE_VER="${PCRE_VER:-8.45}"
CURL_VER="${CURL_VER:-8.7.1}"
OPENSSL_VER="${OPENSSL_VER:-3.0.18}"

PCRE_TARBALL="$TARBALL_DIR/pcre-${PCRE_VER}.tar.gz"
CURL_TARBALL="$TARBALL_DIR/curl-${CURL_VER}.tar.gz"
OPENSSL_TARBALL="$TARBALL_DIR/openssl-${OPENSSL_VER}.tar.gz"

PCRE_SRC="$THIRD_PARTY/pcre-${PCRE_VER}"
CURL_SRC="$THIRD_PARTY/curl-${CURL_VER}"
OPENSSL_SRC="$THIRD_PARTY/openssl-${OPENSSL_VER}"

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

    if [ ! -f "$PCRE_TARBALL" ]; then
        echo "[fetch] Downloading PCRE ${PCRE_VER} (BSD-3-Clause)..."
        curl -fL --retry 3 -o "$PCRE_TARBALL" \
            "https://sourceforge.net/projects/pcre/files/pcre/${PCRE_VER}/pcre-${PCRE_VER}.tar.gz/download" \
        || curl -fL --retry 3 -o "$PCRE_TARBALL" \
            "https://ftp.exim.org/pub/pcre/pcre-${PCRE_VER}.tar.gz"
    fi

    if [ ! -f "$CURL_TARBALL" ]; then
        echo "[fetch] Downloading curl ${CURL_VER} (MIT/curl)..."
        curl -fL --retry 3 -o "$CURL_TARBALL" \
            "https://curl.se/download/curl-${CURL_VER}.tar.gz"
    fi

    if [ ! -f "$OPENSSL_TARBALL" ]; then
        echo "[fetch] Downloading OpenSSL ${OPENSSL_VER} (Apache-2.0)..."
        curl -fL --retry 3 -o "$OPENSSL_TARBALL" \
            "https://github.com/openssl/openssl/releases/download/openssl-${OPENSSL_VER}/openssl-${OPENSSL_VER}.tar.gz"
    fi

    if [ ! -f "$PCRE_SRC/configure" ]; then
        echo "[extract] Extracting PCRE ${PCRE_VER} -> $PCRE_SRC"
        rm -rf "$PCRE_SRC"
        mkdir -p "$PCRE_SRC"
        tar -xzf "$PCRE_TARBALL" -C "$PCRE_SRC" --strip-components=1
    fi

    if [ ! -f "$CURL_SRC/configure" ]; then
        echo "[extract] Extracting curl ${CURL_VER} -> $CURL_SRC"
        rm -rf "$CURL_SRC"
        mkdir -p "$CURL_SRC"
        tar -xzf "$CURL_TARBALL" -C "$CURL_SRC" --strip-components=1
    fi

    if [ ! -f "$OPENSSL_SRC/Configure" ]; then
        echo "[extract] Extracting OpenSSL ${OPENSSL_VER} -> $OPENSSL_SRC"
        rm -rf "$OPENSSL_SRC"
        mkdir -p "$OPENSSL_SRC"
        tar -xzf "$OPENSSL_TARBALL" -C "$OPENSSL_SRC" --strip-components=1
    fi
}

ensure_openssl_arch() {
    local arch="$1"
    local clang_arch="$arch"
    local ssl_target="darwin64-arm64-cc"
    local min_ver="11.0"
    if [ "$arch" = "amd64" ]; then
        clang_arch="x86_64"
        ssl_target="darwin64-x86_64-cc"
        min_ver="10.15"
    fi

    local sysroot="$BUILD_ROOT/sysroot-$arch"
    local ssl_build="$BUILD_ROOT/openssl-$arch"
    local ssl_prefix="$ssl_build/prefix"

    if [ -f "$ssl_prefix/lib/libssl.a" ] && [ -f "$ssl_prefix/lib/libcrypto.a" ] \
       && [ -f "$ssl_prefix/include/openssl/ssl.h" ]; then
        local cur_arch
        cur_arch=$(lipo -archs "$ssl_prefix/lib/libssl.a" 2>/dev/null || true)
        if [ "$cur_arch" = "$clang_arch" ]; then
            echo "[openssl-$arch] Reusing existing static libssl.a + libcrypto.a ($cur_arch)"
            return 0
        fi
    fi

    echo "[openssl-$arch] Building static OpenSSL ${OPENSSL_VER} ($ssl_target)..."
    rm -rf "$ssl_build"
    mkdir -p "$ssl_build"
    (
        cd "$ssl_build"
        CC="/usr/bin/clang" \
        CFLAGS="-arch $clang_arch -mmacosx-version-min=$min_ver -isysroot $HOST_SDK -O2 -fno-common" \
        LDFLAGS="-arch $clang_arch -mmacosx-version-min=$min_ver -isysroot $HOST_SDK -Wl,-syslibroot,$sysroot -L$sysroot/usr/lib -L$sysroot/usr/lib/system" \
        perl "$OPENSSL_SRC/Configure" "$ssl_target" \
            no-shared no-tests no-dso no-async no-engine no-legacy \
            --prefix="$ssl_prefix" \
            --openssldir="/etc/ssl"
        make -j"$JOBS" build_libs
        make install_dev
    )
    local got_arch
    got_arch=$(lipo -archs "$ssl_prefix/lib/libssl.a")
    [ "$got_arch" = "$clang_arch" ] || { echo "FAIL: libssl.a arch=$got_arch expected=$clang_arch" >&2; exit 1; }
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
            /opt/homebrew/*|/usr/local/*)
                echo "FAIL: $dylib links host path $dep" >&2
                exit 1
                ;;
        esac
        if [ ! -e "$sysroot$dep" ]; then
            echo "FAIL: $dylib links $dep which is missing from $sysroot" >&2
            exit 1
        fi
    done
    printf "  OK  %-32s arch=%-6s id=%s deps=[%s]\n" \
        "${dylib#$sysroot}" "$got_arch" "$got_id" "$(echo "$deps" | tr '\n' ' ' | sed 's/ $//')"
}

build_pcre_arch() {
    local arch="$1"
    local clang_arch="$arch"
    local host_triple="aarch64-apple-darwin"
    local min_ver="11.0"
    if [ "$arch" = "amd64" ]; then
        clang_arch="x86_64"
        host_triple="x86_64-apple-darwin"
        min_ver="10.15"
    fi

    local sysroot="$BUILD_ROOT/sysroot-$arch"
    local build_dir="$THIRD_PARTY/pcre-build-$arch"
    [ -d "$sysroot/usr/lib" ] || { echo "FAIL: missing sysroot $sysroot" >&2; exit 1; }

    if [ "$CLEAN_BUILD" -eq 1 ]; then
        rm -rf "$build_dir"
    fi
    mkdir -p "$build_dir"

    local cc_flags="-arch $clang_arch -mmacosx-version-min=$min_ver -isysroot $HOST_SDK -O2 -fPIC -fno-common"
    local ld_flags="-arch $clang_arch -mmacosx-version-min=$min_ver -isysroot $HOST_SDK -Wl,-syslibroot,$sysroot -L$sysroot/usr/lib -L$sysroot/usr/lib/system"

    echo "[pcre-$arch] Configuring upstream PCRE ${PCRE_VER} ($host_triple)..."
    (
        cd "$build_dir"
        CC="/usr/bin/clang" \
        CFLAGS="$cc_flags" \
        LDFLAGS="$ld_flags" \
        AR="/usr/bin/ar" \
        RANLIB="/usr/bin/ranlib" \
        "$PCRE_SRC/configure" \
            --build=aarch64-apple-darwin \
            --host="$host_triple" \
            --prefix=/usr \
            --enable-utf \
            --enable-unicode-properties \
            --enable-static \
            --disable-shared \
            --disable-cpp \
            --disable-pcregrep-libz \
            --disable-pcregrep-libbz2 \
            --disable-pcretest-libedit \
            --disable-pcretest-libreadline

        echo "[pcre-$arch] Building libpcre.a..."
        make -j"$JOBS" libpcre.la

        echo "[pcre-$arch] Linking /usr/lib/libpcre.0.dylib..."
        /usr/bin/clang -dynamiclib \
            -arch "$clang_arch" \
            -mmacosx-version-min="$min_ver" \
            -isysroot "$HOST_SDK" \
            -Wl,-syslibroot,"$sysroot" \
            -L"$sysroot/usr/lib" -L"$sysroot/usr/lib/system" \
            -Wl,-install_name,/usr/lib/libpcre.0.dylib \
            -Wl,-compatibility_version,1.0.0 \
            -Wl,-current_version,1.1.0 \
            -Wl,-force_load,.libs/libpcre.a \
            -Wl,-dead_strip_dylibs \
            -lSystem \
            -o "$build_dir/libpcre.0.dylib"
    )

    install -m 0755 "$build_dir/libpcre.0.dylib" "$sysroot/usr/lib/libpcre.0.dylib"
    ln -sf libpcre.0.dylib "$sysroot/usr/lib/libpcre.dylib"
    verify_staged_dylib "$sysroot/usr/lib/libpcre.0.dylib" "$clang_arch" "/usr/lib/libpcre.0.dylib" "$sysroot"
}

build_curl_arch() {
    local arch="$1"
    local clang_arch="$arch"
    local host_triple="aarch64-apple-darwin"
    local min_ver="11.0"
    if [ "$arch" = "amd64" ]; then
        clang_arch="x86_64"
        host_triple="x86_64-apple-darwin"
        min_ver="10.15"
    fi

    local sysroot="$BUILD_ROOT/sysroot-$arch"
    local ssl_prefix="$BUILD_ROOT/openssl-$arch/prefix"
    local build_dir="$THIRD_PARTY/curl-build-$arch"
    [ -d "$sysroot/usr/lib" ] || { echo "FAIL: missing sysroot $sysroot" >&2; exit 1; }
    [ -f "$sysroot/usr/lib/libz.1.dylib" ] || { echo "FAIL: missing $sysroot/usr/lib/libz.1.dylib" >&2; exit 1; }

    ensure_openssl_arch "$arch"

    if [ "$CLEAN_BUILD" -eq 1 ]; then
        rm -rf "$build_dir"
    fi
    mkdir -p "$build_dir"

    local cc_flags="-arch $clang_arch -mmacosx-version-min=$min_ver -isysroot $HOST_SDK -O2 -fPIC -fno-common"
    local ld_flags="-arch $clang_arch -mmacosx-version-min=$min_ver -isysroot $HOST_SDK -Wl,-syslibroot,$sysroot -L$sysroot/usr/lib -L$sysroot/usr/lib/system -L$ssl_prefix/lib"

    echo "[curl-$arch] Configuring upstream curl ${CURL_VER} ($host_triple, static OpenSSL ${OPENSSL_VER})..."
    (
        cd "$build_dir"
        CC="/usr/bin/clang" \
        CFLAGS="$cc_flags" \
        CPPFLAGS="-I$ssl_prefix/include" \
        LDFLAGS="$ld_flags" \
        LIBS="-lssl -lcrypto -lz -lSystem" \
        PKG_CONFIG="false" \
        AR="/usr/bin/ar" \
        RANLIB="/usr/bin/ranlib" \
        "$CURL_SRC/configure" \
            --build=aarch64-apple-darwin \
            --host="$host_triple" \
            --prefix=/usr \
            --enable-static \
            --disable-shared \
            --with-openssl="$ssl_prefix" \
            --with-zlib="$HOST_SDK/usr" \
            --with-ca-bundle=/etc/ssl/cert.pem \
            --without-libidn2 \
            --without-brotli \
            --without-zstd \
            --without-nghttp2 \
            --without-nghttp3 \
            --without-ngtcp2 \
            --without-libpsl \
            --without-librtmp \
            --without-libssh2 \
            --without-libssh \
            --without-gssapi \
            --without-hyper \
            --without-quiche \
            --without-msh3 \
            --disable-ldap \
            --disable-ldaps \
            --disable-manual \
            --disable-docs \
            --disable-symbol-hiding

        echo "[curl-$arch] Building libcurl.a..."
        make -j"$JOBS" -C lib

        echo "[curl-$arch] Linking /usr/lib/libcurl.4.dylib..."
        /usr/bin/clang -dynamiclib \
            -arch "$clang_arch" \
            -mmacosx-version-min="$min_ver" \
            -isysroot "$HOST_SDK" \
            -Wl,-syslibroot,"$sysroot" \
            -F"$sysroot/System/Library/Frameworks" \
            -L"$sysroot/usr/lib" -L"$sysroot/usr/lib/system" \
            -Wl,-install_name,/usr/lib/libcurl.4.dylib \
            -Wl,-compatibility_version,13.0.0 \
            -Wl,-current_version,13.0.0 \
            -Wl,-exported_symbol,_curl_\* \
            -Wl,-force_load,lib/.libs/libcurl.a \
            "$ssl_prefix/lib/libssl.a" \
            "$ssl_prefix/lib/libcrypto.a" \
            "$sysroot/usr/lib/libz.1.dylib" \
            -framework CoreFoundation \
            -framework SystemConfiguration \
            -Wl,-dead_strip_dylibs \
            -lSystem \
            -o "$build_dir/libcurl.4.dylib"
    )

    install -m 0755 "$build_dir/libcurl.4.dylib" "$sysroot/usr/lib/libcurl.4.dylib"
    ln -sf libcurl.4.dylib "$sysroot/usr/lib/libcurl.dylib"
    verify_staged_dylib "$sysroot/usr/lib/libcurl.4.dylib" "$clang_arch" "/usr/lib/libcurl.4.dylib" "$sysroot"
}

fetch_sources

if [ "$ARCH_MODE" = "arm64" ] || [ "$ARCH_MODE" = "both" ]; then
    build_pcre_arch arm64
    build_curl_arch arm64
fi
if [ "$ARCH_MODE" = "amd64" ] || [ "$ARCH_MODE" = "both" ]; then
    build_pcre_arch amd64
    build_curl_arch amd64
fi

echo "=== build-sysroot-pcre-curl.sh DONE (arch=$ARCH_MODE) ==="
