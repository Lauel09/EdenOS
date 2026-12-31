#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
# build-sysroot-pcre-curl.sh -- Reproducible out-of-tree dual-arch (arm64 + amd64)
# builder for:
#   - PCRE 8.45 (BSD-3-Clause): /usr/lib/libpcre.0.dylib
#   - zstd 1.6.0 (BSD-3-Clause): /usr/lib/libzstd.1.dylib + headers + .pc
#   - sqlite3 (Public Domain, in-tree contrib/sqlite3): /usr/lib/libsqlite3.dylib + headers
#   - curl 8.24.0 (MIT/curl): /usr/lib/libcurl.4.dylib + headers + .pc
#     linked directly against P8-NET-1 staged sysroot shared dylibs:
#     OpenSSL 3.5 (libssl.3/libcrypto.3), nghttp2, ngtcp2, ngtcp2_crypto_ossl,
#     nghttp3, c-ares, libzstd, libz. Zero duplicate vendoring.
#
# Usage: tools/build-sysroot-pcre-curl.sh [--arch arm64|amd64|both] [--only all|pcre|zstd|sqlite3|curl] [--clean]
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
BUILD_ROOT="${EDEN_BUILD_DIR:-${BUILD_ROOT:-$ROOT/../build}}"
mkdir -p "$BUILD_ROOT"
BUILD_ROOT=$(CDPATH= cd -- "$BUILD_ROOT" && pwd -P)
. "$ROOT/tools/build/host-tools.sh"
THIRD_PARTY="$BUILD_ROOT/third_party"
TARBALL_DIR="$THIRD_PARTY/tarballs"
HOST_SDK=${HOST_SDK:-$(eden_find_sdk)}
EDEN_SDK_ARM64="$( (CDPATH= cd -P -- "$BUILD_ROOT/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-arm64.sdk/usr/include" 2>/dev/null && cd ../.. && pwd -P) || echo "$BUILD_ROOT/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk")"
EDEN_SDK_AMD64="$BUILD_ROOT/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-amd64.sdk"
JOBS=${JOBS:-$(sysctl -n hw.ncpu 2>/dev/null || echo 8)}

PCRE_VER="${PCRE_VER:-8.45}"
ZSTD_VER="${ZSTD_VER:-1.6.0}"
CURL_VER="${CURL_VER:-8.24.0}"

PCRE_TARBALL="$TARBALL_DIR/pcre-${PCRE_VER}.tar.gz"
ZSTD_TARBALL="$TARBALL_DIR/zstd-${ZSTD_VER}.tar.gz"
CURL_TARBALL="$TARBALL_DIR/curl-${CURL_VER}.tar.gz"

PCRE_SRC="$THIRD_PARTY/pcre-${PCRE_VER}"
ZSTD_SRC="$THIRD_PARTY/zstd-${ZSTD_VER}"
CURL_SRC="$THIRD_PARTY/curl-${CURL_VER}"
SQLITE_SRC="$ROOT/contrib/sqlite3"

ARCH_MODE="both"
ONLY_COMP="all"
CLEAN_BUILD=0

while [ $# -gt 0 ]; do
    case "$1" in
        --arch)
            shift
            [ $# -gt 0 ] || { echo "usage: $0 [--arch arm64|amd64|both] [--only all|pcre|zstd|sqlite3|curl] [--clean]" >&2; exit 2; }
            ARCH_MODE="$1"
            ;;
        --arch=*)
            ARCH_MODE="${1#--arch=}"
            ;;
        --only)
            shift
            [ $# -gt 0 ] || { echo "usage: $0 [--arch arm64|amd64|both] [--only all|pcre|zstd|sqlite3|curl] [--clean]" >&2; exit 2; }
            ONLY_COMP="$1"
            ;;
        --only=*)
            ONLY_COMP="${1#--only=}"
            ;;
        --clean)
            CLEAN_BUILD=1
            ;;
        *)
            echo "usage: $0 [--arch arm64|amd64|both] [--only all|pcre|zstd|sqlite3|curl] [--clean]" >&2
            exit 2
            ;;
    esac
    shift
done

case "$ARCH_MODE" in
    arm64|amd64|both) ;;
    *) echo "FAIL: unsupported --arch '$ARCH_MODE' (expected arm64|amd64|both)" >&2; exit 2 ;;
esac

LOCK_DIR="$THIRD_PARTY/.build-sysroot-pcre-curl.lock"
LOCK_HELD=0

release_lock() {
    if [ "$LOCK_HELD" -eq 1 ]; then
        rm -rf "$LOCK_DIR" 2>/dev/null || true
        LOCK_HELD=0
    fi
}

acquire_lock() {
    mkdir -p "$THIRD_PARTY"
    local waited=0
    local max_wait=600
    while ! mkdir "$LOCK_DIR" 2>/dev/null; do
        local owner_pid=""
        [ -f "$LOCK_DIR/pid" ] && owner_pid="$(cat "$LOCK_DIR/pid" 2>/dev/null || true)"
        if [ -n "$owner_pid" ] && ! kill -0 "$owner_pid" 2>/dev/null; then
            echo "[lock] Removing stale build-sysroot-pcre-curl lock held by dead PID $owner_pid" >&2
            rm -rf "$LOCK_DIR" 2>/dev/null || true
            continue
        fi
        if [ "$waited" -ge "$max_wait" ]; then
            echo "FAIL: timed out after ${max_wait}s waiting for $LOCK_DIR (pid=${owner_pid:-unknown})" >&2
            exit 1
        fi
        if [ "$waited" -eq 0 ]; then
            echo "[lock] Waiting for concurrent build-sysroot-pcre-curl.sh (pid=${owner_pid:-starting})..." >&2
        fi
        sleep 1
        waited=$((waited + 1))
    done
    LOCK_HELD=1
    echo "$$" > "$LOCK_DIR/pid"
    trap release_lock EXIT INT TERM
}

fetch_sources() {
    mkdir -p "$TARBALL_DIR"

    if [ "$ONLY_COMP" = "all" ] || [ "$ONLY_COMP" = "pcre" ]; then
        if [ ! -f "$PCRE_TARBALL" ]; then
            echo "[fetch] Downloading PCRE ${PCRE_VER} (BSD-3-Clause)..."
            (
                curl -4 -fL --retry 3 -o "${PCRE_TARBALL}.tmp.$$" \
                    "https://sourceforge.net/projects/pcre/files/pcre/${PCRE_VER}/pcre-${PCRE_VER}.tar.gz/download" \
                || curl -4 -fL --retry 3 -o "${PCRE_TARBALL}.tmp.$$" \
                    "https://ftp.exim.org/pub/pcre/pcre-${PCRE_VER}.tar.gz"
            ) && mv -f "${PCRE_TARBALL}.tmp.$$" "$PCRE_TARBALL"
        fi
        if [ ! -f "$PCRE_SRC/configure" ]; then
            echo "[extract] Extracting PCRE ${PCRE_VER} -> $PCRE_SRC"
            rm -rf "$PCRE_SRC" && mkdir -p "$PCRE_SRC"
            tar -xzf "$PCRE_TARBALL" -C "$PCRE_SRC" --strip-components=1
        fi
    fi

    if [ "$ONLY_COMP" = "all" ] || [ "$ONLY_COMP" = "zstd" ] || [ "$ONLY_COMP" = "curl" ]; then
        if [ ! -f "$ZSTD_TARBALL" ]; then
            echo "[fetch] Downloading zstd ${ZSTD_VER} (BSD-3-Clause)..."
            curl -4 -fL --retry 3 -o "${ZSTD_TARBALL}.tmp.$$" \
                "https://github.com/facebook/zstd/releases/download/v${ZSTD_VER}/zstd-${ZSTD_VER}.tar.gz" \
                && mv -f "${ZSTD_TARBALL}.tmp.$$" "$ZSTD_TARBALL"
        fi
        if [ ! -f "$ZSTD_SRC/lib/zstd.h" ]; then
            echo "[extract] Extracting zstd ${ZSTD_VER} -> $ZSTD_SRC"
            rm -rf "$ZSTD_SRC" && mkdir -p "$ZSTD_SRC"
            tar -xzf "$ZSTD_TARBALL" -C "$ZSTD_SRC" --strip-components=1
        fi
    fi

    if [ "$ONLY_COMP" = "all" ] || [ "$ONLY_COMP" = "curl" ]; then
        if [ ! -f "$CURL_TARBALL" ]; then
            echo "[fetch] Downloading curl ${CURL_VER} (MIT/curl)..."
            curl -4 -fL --retry 3 -o "${CURL_TARBALL}.tmp.$$" \
                "https://curl.se/download/curl-${CURL_VER}.tar.gz" \
                && mv -f "${CURL_TARBALL}.tmp.$$" "$CURL_TARBALL"
        fi
        if [ ! -f "$CURL_SRC/configure" ]; then
            echo "[extract] Extracting curl ${CURL_VER} -> $CURL_SRC"
            rm -rf "$CURL_SRC" && mkdir -p "$CURL_SRC"
            tar -xzf "$CURL_TARBALL" -C "$CURL_SRC" --strip-components=1
        fi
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
                echo "FAIL: $dylib links forbidden host/rpath path $dep" >&2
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

stage_headers_to_sdks() {
    local arch="$1"
    local src_inc="$2"
    local sysroot="$BUILD_ROOT/sysroot-$arch"
    mkdir -p "$sysroot/usr/include"
    cp -Rf "$src_inc/"* "$sysroot/usr/include/"
    if [ "$arch" = "arm64" ] && [ -d "$EDEN_SDK_ARM64/usr/include" ]; then
        cp -Rf "$src_inc/"* "$EDEN_SDK_ARM64/usr/include/"
    fi
    if [ "$arch" = "amd64" ] && [ -d "$EDEN_SDK_AMD64/usr/include" ]; then
        cp -Rf "$src_inc/"* "$EDEN_SDK_AMD64/usr/include/"
    fi
}

build_pcre_arch() {
    local arch="$1"
    local clang_arch="$arch"
    local host_triple="aarch64-apple-darwin"
    local min_ver="11.0"
    local arch_extra=""
    if [ "$arch" = "amd64" ]; then
        clang_arch="x86_64"
        host_triple="x86_64-apple-darwin"
        min_ver="10.15"
        arch_extra="-mno-avx -mno-avx2"
    fi

    local sysroot="$BUILD_ROOT/sysroot-$arch"
    local build_dir="$THIRD_PARTY/pcre-build-$arch"
    [ -d "$sysroot/usr/lib" ] || { echo "FAIL: missing sysroot $sysroot" >&2; exit 1; }

    if [ "$CLEAN_BUILD" -eq 0 ] && [ -f "$sysroot/usr/lib/libpcre.0.dylib" ]; then
        local cur_arch
        cur_arch=$(lipo -archs "$sysroot/usr/lib/libpcre.0.dylib" 2>/dev/null || true)
        if [ "$cur_arch" = "$clang_arch" ]; then
            verify_staged_dylib "$sysroot/usr/lib/libpcre.0.dylib" "$clang_arch" "/usr/lib/libpcre.0.dylib" "$sysroot"
            return 0
        fi
    fi

    if [ "$CLEAN_BUILD" -eq 1 ]; then
        rm -rf "$build_dir"
    fi
    mkdir -p "$build_dir"

    local cc_flags="-arch $clang_arch $arch_extra -mmacosx-version-min=$min_ver -isysroot $HOST_SDK -O2 -fPIC -fno-common"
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

        make -j"$JOBS" libpcre.la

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

build_zstd_arch() {
    local arch="$1"
    local clang_arch="$arch"
    local min_ver="11.0"
    local arch_extra=""
    if [ "$arch" = "amd64" ]; then
        clang_arch="x86_64"
        min_ver="10.15"
        arch_extra="-mno-avx -mno-avx2"
    fi

    local sysroot="$BUILD_ROOT/sysroot-$arch"
    local build_dir="$THIRD_PARTY/zstd-${ZSTD_VER}-build-$arch"
    local stage_inc="$build_dir/stage-include"
    [ -d "$sysroot/usr/lib" ] || { echo "FAIL: missing sysroot $sysroot" >&2; exit 1; }

    if [ "$CLEAN_BUILD" -eq 0 ] && [ -f "$sysroot/usr/lib/libzstd.1.dylib" ] && \
       [ -f "$sysroot/usr/include/zstd.h" ] && [ -f "$sysroot/usr/lib/pkgconfig/libzstd.pc" ]; then
        local cur_arch
        cur_arch=$(lipo -archs "$sysroot/usr/lib/libzstd.1.dylib" 2>/dev/null || true)
        if [ "$cur_arch" = "$clang_arch" ]; then
            verify_staged_dylib "$sysroot/usr/lib/libzstd.1.dylib" "$clang_arch" "/usr/lib/libzstd.1.dylib" "$sysroot"
            return 0
        fi
    fi

    if [ "$CLEAN_BUILD" -eq 1 ]; then
        rm -rf "$build_dir"
    fi
    mkdir -p "$build_dir/obj" "$stage_inc" "$sysroot/usr/lib/pkgconfig"

    echo "[zstd-$arch] Building upstream zstd ${ZSTD_VER} (BSD-3-Clause, $clang_arch)..."
    local cc_flags="-arch $clang_arch $arch_extra -mmacosx-version-min=$min_ver -isysroot $HOST_SDK -O2 -fPIC -fno-common -DZSTD_DISABLE_ASM -DZSTD_MULTITHREAD=1 -I$ZSTD_SRC/lib -I$ZSTD_SRC/lib/common"

    local objs=()
    local src obj
    for src in \
        "$ZSTD_SRC"/lib/common/*.c \
        "$ZSTD_SRC"/lib/compress/*.c \
        "$ZSTD_SRC"/lib/decompress/*.c \
        "$ZSTD_SRC"/lib/dictBuilder/*.c; do
        [ -f "$src" ] || continue
        obj="$build_dir/obj/$(basename "$(dirname "$src")")_$(basename "$src" .c).o"
        objs+=("$obj")
        if [ "$CLEAN_BUILD" -eq 1 ] || [ ! -f "$obj" ] || [ "$src" -nt "$obj" ]; then
            /usr/bin/clang $cc_flags -c "$src" -o "$obj" &
            while [ "$(jobs -r | wc -l | tr -d ' ')" -ge "$JOBS" ]; do
                wait -n 2>/dev/null || wait
            done
        fi
    done
    wait

    /usr/bin/clang -dynamiclib \
        -arch "$clang_arch" \
        -mmacosx-version-min="$min_ver" \
        -isysroot "$HOST_SDK" \
        -Wl,-syslibroot,"$sysroot" \
        -L"$sysroot/usr/lib" -L"$sysroot/usr/lib/system" \
        -Wl,-install_name,/usr/lib/libzstd.1.dylib \
        -Wl,-compatibility_version,1.0.0 \
        -Wl,-current_version,"$ZSTD_VER" \
        "${objs[@]}" \
        -Wl,-dead_strip_dylibs \
        -lSystem \
        -o "$build_dir/libzstd.1.dylib"

    install -m 0755 "$build_dir/libzstd.1.dylib" "$sysroot/usr/lib/libzstd.1.dylib"
    ln -sf libzstd.1.dylib "$sysroot/usr/lib/libzstd.dylib"

    cp -f "$ZSTD_SRC/lib/zstd.h" "$ZSTD_SRC/lib/zstd_errors.h" "$ZSTD_SRC/lib/zdict.h" "$stage_inc/"
    stage_headers_to_sdks "$arch" "$stage_inc"

    cat > "$sysroot/usr/lib/pkgconfig/libzstd.pc" <<EOF
prefix=/usr
exec_prefix=\${prefix}
includedir=\${prefix}/include
libdir=\${exec_prefix}/lib

Name: zstd
Description: fast lossless compression algorithm library
Version: ${ZSTD_VER}
Libs: -L\${libdir} -lzstd
Cflags: -I\${includedir}
EOF

    verify_staged_dylib "$sysroot/usr/lib/libzstd.1.dylib" "$clang_arch" "/usr/lib/libzstd.1.dylib" "$sysroot"
}

build_sqlite3_arch() {
    local arch="$1"
    local clang_arch="$arch"
    local min_ver="11.0"
    local arch_extra=""
    if [ "$arch" = "amd64" ]; then
        clang_arch="x86_64"
        min_ver="10.15"
        arch_extra="-mno-avx -mno-avx2"
    fi

    local sysroot="$BUILD_ROOT/sysroot-$arch"
    local build_dir="$THIRD_PARTY/sqlite3-build-$arch"
    local stage_inc="$build_dir/stage-include"
    [ -d "$sysroot/usr/lib" ] || { echo "FAIL: missing sysroot $sysroot" >&2; exit 1; }
    [ -f "$SQLITE_SRC/sqlite3.c" ] || { echo "FAIL: missing in-tree $SQLITE_SRC/sqlite3.c" >&2; exit 1; }

    if [ "$CLEAN_BUILD" -eq 0 ] && [ -f "$sysroot/usr/lib/libsqlite3.dylib" ] && \
       [ -f "$sysroot/usr/include/sqlite3.h" ]; then
        local cur_arch
        cur_arch=$(lipo -archs "$sysroot/usr/lib/libsqlite3.dylib" 2>/dev/null || true)
        if [ "$cur_arch" = "$clang_arch" ]; then
            verify_staged_dylib "$sysroot/usr/lib/libsqlite3.dylib" "$clang_arch" "/usr/lib/libsqlite3.dylib" "$sysroot"
            return 0
        fi
    fi

    if [ "$CLEAN_BUILD" -eq 1 ]; then
        rm -rf "$build_dir"
    fi
    mkdir -p "$build_dir" "$stage_inc" "$sysroot/usr/lib/pkgconfig"

    echo "[sqlite3-$arch] Building in-tree SQLite3 ($clang_arch)..."
    /usr/bin/clang -dynamiclib \
        -arch "$clang_arch" $arch_extra \
        -mmacosx-version-min="$min_ver" \
        -isysroot "$HOST_SDK" \
        -O2 -fPIC -fno-common \
        -DSQLITE_THREADSAFE=1 \
        -DSQLITE_ENABLE_FTS5=1 \
        -DSQLITE_ENABLE_JSON1=1 \
        -DSQLITE_ENABLE_RTREE=1 \
        -DSQLITE_DEFAULT_WAL_SYNCHRONOUS=1 \
        -DUSE_PREAD=1 -DHAVE_USLEEP=1 -D_REENTRANT=1 \
        -Wl,-syslibroot,"$sysroot" \
        -L"$sysroot/usr/lib" -L"$sysroot/usr/lib/system" \
        -Wl,-install_name,/usr/lib/libsqlite3.dylib \
        -Wl,-compatibility_version,9.0.0 \
        -Wl,-current_version,345.0.0 \
        "$SQLITE_SRC/sqlite3.c" \
        -Wl,-dead_strip_dylibs \
        -lSystem \
        -o "$build_dir/libsqlite3.dylib"

    install -m 0755 "$build_dir/libsqlite3.dylib" "$sysroot/usr/lib/libsqlite3.dylib"
    ln -sf libsqlite3.dylib "$sysroot/usr/lib/libsqlite3.0.dylib"

    cp -f "$SQLITE_SRC/sqlite3.h" "$stage_inc/"
    [ -f "$SQLITE_SRC/sqlite3ext.h" ] && cp -f "$SQLITE_SRC/sqlite3ext.h" "$stage_inc/"
    stage_headers_to_sdks "$arch" "$stage_inc"

    verify_staged_dylib "$sysroot/usr/lib/libsqlite3.dylib" "$clang_arch" "/usr/lib/libsqlite3.dylib" "$sysroot"
}

build_curl_arch() {
    local arch="$1"
    local clang_arch="$arch"
    local host_triple="aarch64-apple-darwin19"
    local min_ver="11.0"
    local arch_extra=""
    if [ "$arch" = "amd64" ]; then
        clang_arch="x86_64"
        host_triple="x86_64-apple-darwin19"
        min_ver="10.15"
        arch_extra="-mno-avx -mno-avx2"
    fi

    local sysroot="$BUILD_ROOT/sysroot-$arch"
    local build_dir="$THIRD_PARTY/curl-${CURL_VER}-build-$arch"
    local stage_dir="$THIRD_PARTY/curl-${CURL_VER}-stage-$arch"

    if [ "$CLEAN_BUILD" -eq 0 ] && [ -f "$sysroot/usr/lib/libcurl.4.dylib" ] && \
       [ -f "$sysroot/usr/include/curl/curl.h" ]; then
        local cur_arch
        cur_arch=$(lipo -archs "$sysroot/usr/lib/libcurl.4.dylib" 2>/dev/null || true)
        if [ "$cur_arch" = "$clang_arch" ]; then
            verify_staged_dylib "$sysroot/usr/lib/libcurl.4.dylib" "$clang_arch" "/usr/lib/libcurl.4.dylib" "$sysroot"
            return 0
        fi
    fi

    for req in \
        libssl.3.dylib libcrypto.3.dylib \
        libnghttp2.14.dylib libngtcp2.16.dylib libngtcp2_crypto_ossl.0.dylib \
        libnghttp3.9.dylib libcares.2.dylib libzstd.1.dylib libz.1.dylib; do
        [ -e "$sysroot/usr/lib/$req" ] || { echo "FAIL: missing $sysroot/usr/lib/$req (run P8-NET-1 / zstd first)" >&2; exit 1; }
    done

    if [ "$CLEAN_BUILD" -eq 1 ]; then
        rm -rf "$build_dir"
    fi
    rm -rf "$stage_dir"
    mkdir -p "$build_dir" "$stage_dir"

    local cc_flags="-arch $clang_arch $arch_extra -mmacosx-version-min=$min_ver -isysroot $HOST_SDK -O2 -fPIC -fno-common"
    local cpp_flags="-I$sysroot/usr/include"
    local ld_flags="-arch $clang_arch -mmacosx-version-min=$min_ver -isysroot $HOST_SDK -Wl,-syslibroot,$sysroot -L$sysroot/usr/lib -L$sysroot/usr/lib/system"

    echo "[curl-$arch] Configuring upstream curl ${CURL_VER} ($host_triple, OpenSSL 3.5 + nghttp2 + ngtcp2 + nghttp3 + c-ares + zstd + zlib)..."
    (
        cd "$build_dir"
        CC="/usr/bin/clang" \
        CFLAGS="$cc_flags" \
        CPPFLAGS="$cpp_flags" \
        LDFLAGS="$ld_flags" \
        PKG_CONFIG="$(command -v pkg-config)" \
        PKG_CONFIG_PATH="" \
        PKG_CONFIG_LIBDIR="$sysroot/usr/lib/pkgconfig" \
        PKG_CONFIG_SYSROOT_DIR="$sysroot" \
        AR="/usr/bin/ar" \
        RANLIB="/usr/bin/ranlib" \
        "$CURL_SRC/configure" \
            --build=aarch64-apple-darwin24 \
            --host="$host_triple" \
            --prefix=/usr \
            --enable-static \
            --disable-shared \
            --with-openssl \
            --with-nghttp2 \
            --with-ngtcp2 \
            --with-nghttp3 \
            --enable-ares \
            --with-zstd \
            --with-zlib="$HOST_SDK/usr" \
            --with-ca-bundle=/etc/ssl/cert.pem \
            --without-libidn2 \
            --without-brotli \
            --without-libpsl \
            --without-libssh2 \
            --without-libssh \
            --without-gssapi \
            --without-quiche \
            --disable-ldap \
            --disable-ldaps \
            --disable-manual \
            --disable-docs \
            --disable-symbol-hiding

        echo "[curl-$arch] Building libcurl.a..."
        make -j"$JOBS" -C lib
        make DESTDIR="$stage_dir" -C include install

        echo "[curl-$arch] Linking /usr/lib/libcurl.4.dylib against sysroot shared dylibs..."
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
            "$sysroot/usr/lib/libssl.3.dylib" \
            "$sysroot/usr/lib/libcrypto.3.dylib" \
            "$sysroot/usr/lib/libnghttp2.14.dylib" \
            "$sysroot/usr/lib/libngtcp2.16.dylib" \
            "$sysroot/usr/lib/libngtcp2_crypto_ossl.0.dylib" \
            "$sysroot/usr/lib/libnghttp3.9.dylib" \
            "$sysroot/usr/lib/libcares.2.dylib" \
            "$sysroot/usr/lib/libzstd.1.dylib" \
            "$sysroot/usr/lib/libz.1.dylib" \
            -Wl,-dead_strip_dylibs \
            -lSystem \
            -o "$build_dir/libcurl.4.dylib"
    )

    install -m 0755 "$build_dir/libcurl.4.dylib" "$sysroot/usr/lib/libcurl.4.dylib"
    ln -sf libcurl.4.dylib "$sysroot/usr/lib/libcurl.dylib"
    ln -sf libcurl.4.dylib "$sysroot/usr/lib/libcurl.4.8.0.dylib"

    stage_headers_to_sdks "$arch" "$stage_dir/usr/include"
    if [ -f "$build_dir/libcurl.pc" ]; then
        cp -f "$build_dir/libcurl.pc" "$sysroot/usr/lib/pkgconfig/libcurl.pc"
    fi

    verify_staged_dylib "$sysroot/usr/lib/libcurl.4.dylib" "$clang_arch" "/usr/lib/libcurl.4.dylib" "$sysroot"

    local deps
    deps=$(otool -L "$sysroot/usr/lib/libcurl.4.dylib")
    for req in libssl.3.dylib libcrypto.3.dylib libnghttp2.14.dylib libngtcp2.16.dylib libngtcp2_crypto_ossl.0.dylib libnghttp3.9.dylib libcares.2.dylib libzstd.1.dylib libz.1.dylib; do
        if ! echo "$deps" | grep -q "/usr/lib/$req"; then
            echo "FAIL: libcurl.4.dylib ($arch) missing direct link to /usr/lib/$req" >&2
            exit 1
        fi
    done
    echo "  OK  [$arch] libcurl.4.dylib linked directly to OpenSSL 3.5 + H2 + H3(QUIC) + c-ares + zstd + zlib"
}

acquire_lock
fetch_sources

for a in arm64 amd64; do
    if [ "$ARCH_MODE" = "$a" ] || [ "$ARCH_MODE" = "both" ]; then
        if [ "$ONLY_COMP" = "all" ] || [ "$ONLY_COMP" = "pcre" ]; then
            build_pcre_arch "$a"
        fi
        if [ "$ONLY_COMP" = "all" ] || [ "$ONLY_COMP" = "zstd" ]; then
            build_zstd_arch "$a"
        fi
        if [ "$ONLY_COMP" = "all" ] || [ "$ONLY_COMP" = "sqlite3" ]; then
            build_sqlite3_arch "$a"
        fi
        if [ "$ONLY_COMP" = "all" ] || [ "$ONLY_COMP" = "curl" ]; then
            build_curl_arch "$a"
        fi
    fi
done

echo "=== build-sysroot-pcre-curl.sh DONE (arch=$ARCH_MODE, only=$ONLY_COMP) ==="
