#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
# build-heimdal-openldap.sh -- Reproducible out-of-tree dual-arch (arm64 + amd64) builder
# for upstream Heimdal (BSD-3-Clause) and OpenLDAP liblber/libldap (OpenLDAP Public License)
# staged into ../build/third_party/{heimdal,openldap}-{arm64,amd64}.
#
# Usage: tools/build-heimdal-openldap.sh [--arch arm64|amd64|both] [--clean]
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
_extra_path=""
[ -n "$BREW_PREFIX" ] && [ -d "$BREW_PREFIX/bin" ] && _extra_path="${_extra_path:+$_extra_path:}$BREW_PREFIX/bin"
[ -d /usr/local/bin ] && _extra_path="${_extra_path:+$_extra_path:}/usr/local/bin"
export PATH="${_extra_path:+$_extra_path:}${PATH:-/usr/bin:/bin:/usr/sbin:/sbin}:/usr/bin:/bin:/usr/sbin:/sbin"

HOST_ARCH="$(uname -m)"
case "$HOST_ARCH" in
    arm64) HOST_BUILD_TRIPLET="aarch64-apple-darwin" ;;
    *)     HOST_BUILD_TRIPLET="${HOST_ARCH}-apple-darwin" ;;
esac

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd -P)
BUILD_ROOT=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
THIRD_PARTY="$BUILD_ROOT/third_party"
TARBALL_DIR="$THIRD_PARTY/tarballs"
HOST_SDK=${HOST_SDK:-$(eden_find_sdk)}
JOBS=${JOBS:-$(sysctl -n hw.ncpu 2>/dev/null || echo 8)}

OPENSSL_VER="${OPENSSL_VER:-3.0.18}"
HEIMDAL_VER="${HEIMDAL_VER:-7.8.0}"
OPENLDAP_VER="${OPENLDAP_VER:-2.6.16}"

OPENSSL_URL="https://github.com/openssl/openssl/releases/download/openssl-${OPENSSL_VER}/openssl-${OPENSSL_VER}.tar.gz"
HEIMDAL_URL="https://github.com/heimdal/heimdal/releases/download/heimdal-${HEIMDAL_VER}/heimdal-${HEIMDAL_VER}.tar.gz"
OPENLDAP_URL="https://www.openldap.org/software/download/OpenLDAP/openldap-release/openldap-${OPENLDAP_VER}.tgz"

OPENSSL_TARBALL="$TARBALL_DIR/openssl-${OPENSSL_VER}.tar.gz"
HEIMDAL_TARBALL="$TARBALL_DIR/heimdal-${HEIMDAL_VER}.tar.gz"
OPENLDAP_TARBALL="$TARBALL_DIR/openldap-${OPENLDAP_VER}.tgz"

OPENSSL_SRC="$THIRD_PARTY/openssl-${OPENSSL_VER}"
HEIMDAL_SRC="$THIRD_PARTY/heimdal-${HEIMDAL_VER}"
OPENLDAP_SRC="$THIRD_PARTY/openldap-${OPENLDAP_VER}"
HOST_TOOLS_DIR="$THIRD_PARTY/heimdal-host-tools"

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
        -h|--help)
            echo "usage: $0 [--arch arm64|amd64|both] [--clean]"
            exit 0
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
    if [ ! -f "$OPENSSL_TARBALL" ]; then
        echo "[fetch] Downloading OpenSSL ${OPENSSL_VER}..."
        curl -fL --retry 3 -o "$OPENSSL_TARBALL" "$OPENSSL_URL"
    fi
    if [ ! -f "$HEIMDAL_TARBALL" ]; then
        echo "[fetch] Downloading Heimdal ${HEIMDAL_VER}..."
        curl -fL --retry 3 -o "$HEIMDAL_TARBALL" "$HEIMDAL_URL"
    fi
    if [ ! -f "$OPENLDAP_TARBALL" ]; then
        echo "[fetch] Downloading OpenLDAP ${OPENLDAP_VER}..."
        curl -fL --retry 3 -o "$OPENLDAP_TARBALL" "$OPENLDAP_URL"
    fi

    if [ ! -f "$OPENSSL_SRC/Configure" ]; then
        echo "[extract] Extracting OpenSSL ${OPENSSL_VER} -> $OPENSSL_SRC"
        rm -rf "$OPENSSL_SRC"
        mkdir -p "$OPENSSL_SRC"
        tar -xzf "$OPENSSL_TARBALL" -C "$OPENSSL_SRC" --strip-components=1
    fi
    if [ ! -f "$HEIMDAL_SRC/configure" ]; then
        echo "[extract] Extracting Heimdal ${HEIMDAL_VER} -> $HEIMDAL_SRC"
        rm -rf "$HEIMDAL_SRC"
        mkdir -p "$HEIMDAL_SRC"
        tar -xzf "$HEIMDAL_TARBALL" -C "$HEIMDAL_SRC" --strip-components=1
    fi
    if [ ! -f "$OPENLDAP_SRC/configure" ]; then
        echo "[extract] Extracting OpenLDAP ${OPENLDAP_VER} -> $OPENLDAP_SRC"
        rm -rf "$OPENLDAP_SRC"
        mkdir -p "$OPENLDAP_SRC"
        tar -xzf "$OPENLDAP_TARBALL" -C "$OPENLDAP_SRC" --strip-components=1
    fi

    # Guard Heimdal's optional macOS CoreFoundation plist config reader behind
    # EDEN_HEIMDAL_NO_CF so Kerberos.framework stays self-contained on libSystem.
    python3 - "$HEIMDAL_SRC/lib/krb5/config_file.c" <<'PY'
import sys
p = sys.argv[1]
s = open(p, encoding="utf-8").read()
if "EDEN_HEIMDAL_NO_CF" not in s:
    s = s.replace("#ifdef __APPLE__", "#if defined(__APPLE__) && !defined(EDEN_HEIMDAL_NO_CF)")
    s = s.replace("#if defined(__APPLE__)", "#if defined(__APPLE__) && !defined(EDEN_HEIMDAL_NO_CF)")
    open(p, "w", encoding="utf-8").write(s)
PY
}

ensure_openssl_arch() {
    local arch="$1"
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
    local ssl_build="$BUILD_ROOT/openssl-$arch"
    local ssl_prefix="$ssl_build/prefix"

    if [ -f "$ssl_prefix/lib/libcrypto.a" ] && [ -f "$ssl_prefix/lib/libssl.a" ] && [ -f "$ssl_prefix/include/openssl/opensslv.h" ]; then
        local cur_arch
        cur_arch=$(lipo -archs "$ssl_prefix/lib/libcrypto.a" 2>/dev/null || true)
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
        CFLAGS="-arch $clang_arch $arch_cflags -mmacosx-version-min=$min_ver -isysroot $HOST_SDK -O2 -fno-common -fPIC" \
        LDFLAGS="-arch $clang_arch $arch_cflags -mmacosx-version-min=$min_ver -isysroot $HOST_SDK -Wl,-syslibroot,$sysroot -L$sysroot/usr/lib -L$sysroot/usr/lib/system" \
        perl "$OPENSSL_SRC/Configure" "$ssl_target" \
            no-shared no-tests no-dso no-async no-engine no-legacy $ssl_extra_opts \
            --prefix="$ssl_prefix" \
            --openssldir="/etc/ssl"
        make -j"$JOBS" build_libs
        make install_dev
    )
}

build_openldap_arch() {
    local arch="$1"
    local clang_arch="$arch"
    local host_triple="aarch64-apple-darwin"
    local min_ver="11.0"
    local arch_cflags=""
    if [ "$arch" = "amd64" ]; then
        clang_arch="x86_64"
        host_triple="x86_64-apple-darwin"
        min_ver="10.15"
        arch_cflags="-march=penryn -mno-avx -mno-avx2 -mno-fma"
    fi

    local sysroot="$BUILD_ROOT/sysroot-$arch"
    local ssl_prefix="$BUILD_ROOT/openssl-$arch/prefix"
    local bld="$THIRD_PARTY/openldap-build-$arch"
    local pfx="$THIRD_PARTY/openldap-$arch"

    [ -d "$sysroot/usr/lib" ] || { echo "FAIL: missing sysroot $sysroot" >&2; exit 1; }
    ensure_openssl_arch "$arch"

    if [ "$CLEAN_BUILD" -eq 1 ]; then
        rm -rf "$bld" "$pfx"
    fi

    if [ -f "$pfx/lib/liblber.a" ] && [ -f "$pfx/lib/libldap.a" ] && [ -f "$pfx/include/ldap.h" ]; then
        local a1 a2
        a1=$(lipo -archs "$pfx/lib/liblber.a" 2>/dev/null || true)
        a2=$(lipo -archs "$pfx/lib/libldap.a" 2>/dev/null || true)
        if [ "$a1" = "$clang_arch" ] && [ "$a2" = "$clang_arch" ]; then
            echo "[openldap-$arch] Using existing static liblber.a + libldap.a ($clang_arch)"
            return 0
        fi
    fi

    echo "[openldap-$arch] Configuring OpenLDAP ${OPENLDAP_VER} ($host_triple)..."
    rm -rf "$bld" "$pfx"
    mkdir -p "$bld"
    (
        cd "$bld"
        CC="/usr/bin/clang" \
        CFLAGS="-arch $clang_arch $arch_cflags -mmacosx-version-min=$min_ver -isysroot $HOST_SDK -O2 -fno-common -fPIC -Wno-implicit-function-declaration" \
        CPPFLAGS="-I$ssl_prefix/include" \
        LDFLAGS="-arch $clang_arch $arch_cflags -mmacosx-version-min=$min_ver -isysroot $HOST_SDK -Wl,-syslibroot,$sysroot -L$sysroot/usr/lib -L$sysroot/usr/lib/system -L$ssl_prefix/lib" \
        LIBS="-lSystem" \
        AR="/usr/bin/ar" \
        RANLIB="/usr/bin/ranlib" \
        ac_cv_header_resolv_h=no \
        ol_cv_lib_resolver=no \
        ol_cv_pthread_select_yields=yes \
        ac_cv_func_memcmp_working=yes \
        "$OPENLDAP_SRC/configure" \
            --build="$HOST_BUILD_TRIPLET" \
            --host="$host_triple" \
            --prefix="$pfx" \
            --disable-slapd \
            --disable-balancer \
            --disable-shared \
            --enable-static \
            --with-tls=openssl \
            --without-cyrus-sasl \
            --without-fetch \
            --with-threads=posix \
            --disable-debug

        # Ensure HAVE_RES_QUERY / HAVE_DN_EXPAND are disabled so libldap has zero libresolv dep.
        python3 - "$bld/include/portable.h" <<'PY'
import re, sys
p = sys.argv[1]
s = open(p, encoding="utf-8").read()
for sym in ("HAVE_RES_QUERY", "HAVE_DN_EXPAND", "HAVE_RESOLV_H"):
    s = re.sub(rf"^#define\s+{sym}\b.*$", f"/* #undef {sym} */", s, flags=re.M)
open(p, "w", encoding="utf-8").write(s)
PY

        make -j"$JOBS" -C include
        make -j"$JOBS" -C libraries/liblber liblber.la
        make -j"$JOBS" -C libraries/libldap libldap.la
        make -C include install
        make -C libraries/liblber install
        make -C libraries/libldap install
    )

    for lib in liblber.a libldap.a; do
        local got
        got=$(lipo -archs "$pfx/lib/$lib")
        [ "$got" = "$clang_arch" ] || { echo "FAIL: $pfx/lib/$lib arch=$got expected=$clang_arch" >&2; exit 1; }
    done
    echo "[openldap-$arch] Built static liblber.a + libldap.a ($clang_arch)"
}

build_heimdal_arch() {
    local arch="$1"
    local clang_arch="$arch"
    local host_triple="aarch64-apple-darwin"
    local min_ver="11.0"
    local arch_cflags=""
    if [ "$arch" = "amd64" ]; then
        clang_arch="x86_64"
        host_triple="x86_64-apple-darwin"
        min_ver="10.15"
        arch_cflags="-march=penryn -mno-avx -mno-avx2 -mno-fma"
    fi

    local sysroot="$BUILD_ROOT/sysroot-$arch"
    local bld="$THIRD_PARTY/heimdal-build-$arch"
    local pfx="$THIRD_PARTY/heimdal-$arch"

    [ -d "$sysroot/usr/lib" ] || { echo "FAIL: missing sysroot $sysroot" >&2; exit 1; }

    if [ "$CLEAN_BUILD" -eq 1 ]; then
        rm -rf "$bld" "$pfx"
    fi

    if [ -f "$pfx/lib/libkrb5.a" ] && [ -f "$pfx/lib/libgssapi.a" ] && [ -f "$pfx/lib/libasn1.a" ]; then
        local a1 a2
        a1=$(lipo -archs "$pfx/lib/libkrb5.a" 2>/dev/null || true)
        a2=$(lipo -archs "$pfx/lib/libgssapi.a" 2>/dev/null || true)
        if [ "$a1" = "$clang_arch" ] && [ "$a2" = "$clang_arch" ]; then
            echo "[heimdal-$arch] Using existing static Heimdal archives ($clang_arch)"
            return 0
        fi
    fi

    local cross_args=()
    if [ "$arch" = "amd64" ]; then
        if [ ! -x "$HOST_TOOLS_DIR/asn1_compile" ] || [ ! -x "$HOST_TOOLS_DIR/compile_et" ] || [ ! -x "$HOST_TOOLS_DIR/slc" ] || [ ! -f "$THIRD_PARTY/heimdal-arm64/include/roken.h" ]; then
            echo "[heimdal-amd64] Native host tools not found; building arm64 first to populate $HOST_TOOLS_DIR..."
            build_heimdal_arch arm64
        fi
        cross_args+=("--with-cross-tools=$HOST_TOOLS_DIR")
    fi

    echo "[heimdal-$arch] Configuring Heimdal ${HEIMDAL_VER} ($host_triple)..."
    rm -rf "$bld" "$pfx"
    mkdir -p "$bld" "$pfx/lib" "$pfx/include"
    (
        cd "$bld"
        CC="/usr/bin/clang" \
        CFLAGS="-arch $clang_arch $arch_cflags -mmacosx-version-min=$min_ver -isysroot $HOST_SDK -O2 -fno-common -fPIC -DEDEN_HEIMDAL_NO_CF -Wno-implicit-function-declaration -Wno-deprecated-declarations -Wno-incompatible-function-pointer-types" \
        LDFLAGS="-arch $clang_arch $arch_cflags -mmacosx-version-min=$min_ver -isysroot $HOST_SDK -Wl,-syslibroot,$sysroot -L$sysroot/usr/lib -L$sysroot/usr/lib/system" \
        LIBS="-lSystem" \
        AR="/usr/bin/ar" \
        RANLIB="/usr/bin/ranlib" \
        ac_cv_header_dispatch_dispatch_h=no \
        ac_cv_header_CommonCrypto_CommonDigest_h=no \
        ac_cv_header_CommonCrypto_CommonCryptor_h=no \
        ac_cv_header_resolv_h=no \
        ac_cv_header_dns_h=no \
        ac_cv_search_res_search=no \
        ac_cv_search_dn_expand=no \
        ac_cv_search_res_nsearch=no \
        ac_cv_lib_resolv_res_search=no \
        ac_cv_lib_resolv_dn_expand=no \
        ac_cv_func_res_search=no \
        ac_cv_func_res_nsearch=no \
        ac_cv_func_dn_expand=no \
        ac_cv_func_dns_search=no \
        "$HEIMDAL_SRC/configure" \
            --build="$HOST_BUILD_TRIPLET" \
            --host="$host_triple" \
            --prefix="$pfx" \
            --disable-shared \
            --enable-static \
            --with-pic \
            --disable-sqlite-cache \
            --without-sqlite3 \
            --without-openldap \
            --without-berkeley-db \
            --disable-ndbm-db \
            --disable-mdb-db \
            --without-readline \
            --without-libedit \
            --without-libintl \
            --without-capng \
            --without-x \
            --without-openssl \
            --with-hcrypto-default-backend=hcrypto \
            --disable-heimdal-documentation \
            --disable-afs-support \
            --disable-otp \
            --disable-kcm \
            --disable-pk-init \
            --disable-kx509 \
            --disable-digest \
            --enable-pthread-support \
            ${cross_args[@]+"${cross_args[@]}"}

        # Undefine macOS-framework and libresolv hooks so static archives link cleanly
        # against libSystem.B.dylib only on both arm64 and amd64 sysroots.
        python3 - "$bld/include/config.h" <<'PY'
import re, sys
p = sys.argv[1]
s = open(p, encoding="utf-8").read()
for sym in (
    "HAVE_FRAMEWORK_SECURITY",
    "HAVE_DNS_SEARCH",
    "HAVE_RES_SEARCH",
    "HAVE_RES_NSEARCH",
    "HAVE_RES_NDESTROY",
    "HAVE_DN_EXPAND",
    "HAVE_GCD",
    "HAVE_DISPATCH_DISPATCH_H",
    "HAVE_COMMONCRYPTO_COMMONDIGEST_H",
    "HAVE_COMMONCRYPTO_COMMONCRYPTOR_H",
):
    s = re.sub(rf"^#define\s+{sym}\b.*$", f"/* #undef {sym} */", s, flags=re.M)
open(p, "w", encoding="utf-8").write(s)
PY

        # For cross-builds (amd64), reuse the clean Darwin 64-bit krb5-types.h and
        # roken.h generated during the native arm64 build (identical LP64 Darwin ABI
        # and <sys/errno.h> values) so make-roken never emits bogus errno redefines.
        if [ "$arch" = "amd64" ]; then
            cp -f "$THIRD_PARTY/heimdal-arm64/include/krb5-types.h" "$bld/include/krb5-types.h"
            touch "$bld/include/krb5-types.h"
            make -C include all-recursive
            mkdir -p "$bld/lib/roken"
            cat > "$bld/lib/roken/make-roken" <<EOF
#!/bin/sh
cat "$THIRD_PARTY/heimdal-arm64/include/roken.h"
EOF
            chmod 0755 "$bld/lib/roken/make-roken"
            touch "$bld/lib/roken/make-roken.c" "$bld/lib/roken/make-roken"
            cp -f "$THIRD_PARTY/heimdal-arm64/include/roken.h" "$bld/lib/roken/roken.h"
            cp -f "$THIRD_PARTY/heimdal-arm64/include/roken.h" "$bld/include/roken.h"
        else
            make -j"$JOBS" -C include
        fi

        make -j"$JOBS" -C lib/roken libroken.la
        make -C lib/roken all-local
        make -j"$JOBS" -C lib/vers libvers.la
        make -C lib/vers all-local
        make -j"$JOBS" -C lib/com_err libcom_err.la
        make -C lib/com_err all-local
        if [ "$arch" = "arm64" ]; then
            make -j"$JOBS" -C lib/com_err compile_et
        fi
        make -j"$JOBS" -C lib/base libheimbase.la
        make -C lib/base all-local
        make -j"$JOBS" -C lib/wind libwind.la
        make -C lib/wind all-local
        if [ "$arch" = "arm64" ]; then
            make -j"$JOBS" -C lib/asn1 asn1_compile
        fi
        make -j"$JOBS" -C lib/asn1 libasn1.la
        make -C lib/asn1 all-local
        make -j"$JOBS" -C lib/hcrypto libhcrypto.la
        make -C lib/hcrypto all-local
        if [ "$arch" = "arm64" ]; then
            make -j"$JOBS" -C lib/libedit
            make -j"$JOBS" -C lib/sl libsl.la slc
            mkdir -p "$HOST_TOOLS_DIR"
            cp -f "$bld/lib/com_err/compile_et" "$HOST_TOOLS_DIR/compile_et"
            cp -f "$bld/lib/asn1/asn1_compile" "$HOST_TOOLS_DIR/asn1_compile"
            cp -f "$bld/lib/sl/slc" "$HOST_TOOLS_DIR/slc"
            chmod 0755 "$HOST_TOOLS_DIR/compile_et" "$HOST_TOOLS_DIR/asn1_compile" "$HOST_TOOLS_DIR/slc"
        fi
        make -j"$JOBS" -C lib/hx509 libhx509.la
        make -C lib/hx509 all-local
        make -j"$JOBS" -C lib/ipc libheim-ipcc.la
        make -C lib/ipc all-local
        make -j"$JOBS" -C lib/krb5 libkrb5.la
        make -C lib/krb5 all-local
        make -j"$JOBS" -C lib/ntlm libheimntlm.la
        make -C lib/ntlm all-local
        make -j"$JOBS" -C lib/gssapi libgssapi.la
        make -C lib/gssapi all-local

        # Stage static archives and headers cleanly into $pfx
        cp -f \
            lib/roken/.libs/libroken.a \
            lib/vers/.libs/libvers.a \
            lib/com_err/.libs/libcom_err.a \
            lib/base/.libs/libheimbase.a \
            lib/wind/.libs/libwind.a \
            lib/asn1/.libs/libasn1.a \
            lib/hcrypto/.libs/libhcrypto.a \
            lib/hx509/.libs/libhx509.a \
            lib/ipc/.libs/libheim-ipcc.a \
            lib/krb5/.libs/libkrb5.a \
            lib/ntlm/.libs/libheimntlm.a \
            lib/gssapi/.libs/libgssapi.a \
            "$pfx/lib/"
        cp -Rf "$bld/include/"* "$pfx/include/"
        mkdir -p "$pfx/include/gssapi"
        cp -f "$HEIMDAL_SRC/lib/gssapi/gssapi/"*.h "$pfx/include/gssapi/"
        cp -f "$bld/lib/gssapi/gssapi/"*.h "$pfx/include/gssapi/" 2>/dev/null || true
    )

    for lib in libkrb5.a libgssapi.a libasn1.a libhcrypto.a libhx509.a libroken.a libwind.a libheimbase.a libcom_err.a libheimntlm.a; do
        local got
        got=$(lipo -archs "$pfx/lib/$lib")
        [ "$got" = "$clang_arch" ] || { echo "FAIL: $pfx/lib/$lib arch=$got expected=$clang_arch" >&2; exit 1; }
    done
    echo "[heimdal-$arch] Built all static Heimdal archives ($clang_arch)"
}

fetch_sources

if [ "$ARCH_MODE" = "arm64" ] || [ "$ARCH_MODE" = "both" ]; then
    build_openldap_arch arm64
    build_heimdal_arch arm64
fi
if [ "$ARCH_MODE" = "amd64" ] || [ "$ARCH_MODE" = "both" ]; then
    build_openldap_arch amd64
    build_heimdal_arch amd64
fi

echo "=== build-heimdal-openldap.sh DONE (arch=$ARCH_MODE) ==="
