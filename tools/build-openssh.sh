#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
# build-openssh.sh -- Reproducible out-of-tree dual-arch (arm64 + amd64) builder
# for upstream OpenSSH Portable (BSD/ISC) linked statically with Apache-2.0 OpenSSL 3.x.
#
# Usage: tools/build-openssh.sh [--arch arm64|amd64|both] [--clean]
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
OPENSSH_VER="${OPENSSH_VER:-9.9p2}"
OPENSSL_TARBALL="$TARBALL_DIR/openssl-${OPENSSL_VER}.tar.gz"
OPENSSH_TARBALL="$TARBALL_DIR/openssh-${OPENSSH_VER}.tar.gz"
OPENSSL_SRC="$THIRD_PARTY/openssl-${OPENSSL_VER}"
OPENSSH_SRC="$THIRD_PARTY/openssh-portable"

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
    if [ ! -f "$OPENSSL_TARBALL" ]; then
        echo "[fetch] Downloading OpenSSL ${OPENSSL_VER}..."
        curl -fL --retry 3 -o "$OPENSSL_TARBALL" \
            "https://github.com/openssl/openssl/releases/download/openssl-${OPENSSL_VER}/openssl-${OPENSSL_VER}.tar.gz"
    fi
    if [ ! -f "$OPENSSH_TARBALL" ]; then
        echo "[fetch] Downloading OpenSSH ${OPENSSH_VER}..."
        curl -fL --retry 3 -o "$OPENSSH_TARBALL" \
            "https://cdn.openbsd.org/pub/OpenBSD/OpenSSH/portable/openssh-${OPENSSH_VER}.tar.gz"
    fi

    if [ ! -f "$OPENSSL_SRC/Configure" ]; then
        echo "[extract] Extracting OpenSSL ${OPENSSL_VER} -> $OPENSSL_SRC"
        rm -rf "$OPENSSL_SRC"
        mkdir -p "$OPENSSL_SRC"
        tar -xzf "$OPENSSL_TARBALL" -C "$OPENSSL_SRC" --strip-components=1
    fi
    if [ ! -f "$OPENSSH_SRC/configure" ]; then
        echo "[extract] Extracting OpenSSH ${OPENSSH_VER} -> $OPENSSH_SRC"
        rm -rf "$OPENSSH_SRC"
        mkdir -p "$OPENSSH_SRC"
        tar -xzf "$OPENSSH_TARBALL" -C "$OPENSSH_SRC" --strip-components=1
    fi

    # Fallback to openpty() name / ptsname() if ttyname(*ttyfd) returns NULL
    # (needed on EdenOS amd64 libSystem where openpty succeeds and populates
    # the slave name buffer even when ttyname() cannot resolve the fd).
    python3 - "$OPENSSH_SRC/sshpty.c" <<'PY'
import sys
p = sys.argv[1]
s = open(p, encoding="utf-8").read()
old = """\ti = openpty(ptyfd, ttyfd, NULL, NULL, NULL);
\tif (i == -1) {
\t\terror("openpty: %.100s", strerror(errno));
\t\treturn 0;
\t}
\tname = ttyname(*ttyfd);
\tif (!name)
\t\tfatal("openpty returns device for which ttyname fails.");"""
new = """\tchar tmpname[128] = "";
\ti = openpty(ptyfd, ttyfd, tmpname, NULL, NULL);
\tif (i == -1) {
\t\terror("openpty: %.100s", strerror(errno));
\t\treturn 0;
\t}
\tname = ttyname(*ttyfd);
\tif (!name && tmpname[0] != '\\0')
\t\tname = tmpname;
\tif (!name) {
\t\textern char *ptsname(int);
\t\tname = ptsname(*ptyfd);
\t}
\tif (!name)
\t\tfatal("openpty returns device for which ttyname fails.");"""
if old in s:
    s = s.replace(old, new, 1)
    open(p, "w", encoding="utf-8").write(s)
elif 'name = ptsname(*ptyfd);' in s and 'extern char *ptsname(int);' not in s:
    s = s.replace('\tif (!name)\n\t\tname = ptsname(*ptyfd);', '\tif (!name) {\n\t\textern char *ptsname(int);\n\t\tname = ptsname(*ptyfd);\n\t}', 1)
    open(p, "w", encoding="utf-8").write(s)
PY
}

build_openssl_arch() {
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

    if [ "$CLEAN_BUILD" -eq 1 ]; then
        rm -rf "$ssl_build"
    fi

    if [ -f "$ssl_prefix/lib/libcrypto.a" ] && [ -f "$ssl_prefix/include/openssl/opensslv.h" ]; then
        local cur_arch
        cur_arch=$(lipo -archs "$ssl_prefix/lib/libcrypto.a" 2>/dev/null || true)
        if [ "$cur_arch" = "$clang_arch" ]; then
            echo "[openssl-$arch] Using existing static libcrypto.a ($cur_arch)"
            return 0
        fi
        rm -rf "$ssl_build"
    fi

    echo "[openssl-$arch] Configuring static OpenSSL ${OPENSSL_VER} ($ssl_target)..."
    mkdir -p "$ssl_build"
    (
        cd "$ssl_build"
        CC="/usr/bin/clang" \
        CFLAGS="-arch $clang_arch $arch_cflags -mmacosx-version-min=$min_ver -isysroot $HOST_SDK -O2 -fno-common" \
        LDFLAGS="-arch $clang_arch $arch_cflags -mmacosx-version-min=$min_ver -isysroot $HOST_SDK -Wl,-syslibroot,$sysroot -L$sysroot/usr/lib -L$sysroot/usr/lib/system" \
        perl "$OPENSSL_SRC/Configure" "$ssl_target" \
            no-shared no-tests no-dso no-async no-engine no-legacy $ssl_extra_opts \
            --prefix="$ssl_prefix" \
            --openssldir="/etc/ssl"
        make -j"$JOBS" build_libs
        make install_dev
    )
    local got_arch
    got_arch=$(lipo -archs "$ssl_prefix/lib/libcrypto.a")
    [ "$got_arch" = "$clang_arch" ] || { echo "FAIL: libcrypto.a arch=$got_arch expected=$clang_arch" >&2; exit 1; }
    echo "[openssl-$arch] Built static libcrypto.a ($got_arch)"
}

build_openssh_arch() {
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
    local ssh_build="$BUILD_ROOT/openssh-$arch"

    [ -d "$sysroot/usr/lib" ] || { echo "FAIL: missing sysroot $sysroot" >&2; exit 1; }

    build_openssl_arch "$arch"

    if [ "$CLEAN_BUILD" -eq 1 ]; then
        rm -rf "$ssh_build"
    fi
    mkdir -p "$ssh_build"

    local cc_flags="-arch $clang_arch $arch_cflags -mmacosx-version-min=$min_ver -isysroot $HOST_SDK -O2 -fno-common"
    local ld_flags="-arch $clang_arch $arch_cflags -mmacosx-version-min=$min_ver -isysroot $HOST_SDK -Wl,-syslibroot,$sysroot -Wl,-dead_strip_dylibs -L$sysroot/usr/lib -L$sysroot/usr/lib/system -L$ssl_prefix/lib"

    echo "[openssh-$arch] Configuring OpenSSH ${OPENSSH_VER} ($host_triple)..."
    (
        cd "$ssh_build"
        CC="/usr/bin/clang" \
        CFLAGS="$cc_flags" \
        CPPFLAGS="-I$ssl_prefix/include" \
        LDFLAGS="$ld_flags" \
        LIBS="-lSystem" \
        AR="/usr/bin/ar" \
        RANLIB="/usr/bin/ranlib" \
        ac_cv_search_res_query=no \
        ac_cv_search_dn_expand=no \
        ac_cv_search___b64_ntop=no \
        ac_cv_search_b64_ntop=no \
        ac_cv_lib_resolv_res_query=no \
        ac_cv_lib_resolv_res_9_query=no \
        ac_cv_lib_sandbox_sandbox_apply=no \
        ac_cv_func_res_query=no \
        ac_cv_func_b64_ntop=no \
        ac_cv_func_explicit_bzero=no \
        ac_cv_func_closefrom=no \
        ac_cv_func_sandbox_init=no \
        ac_cv_header_sandbox_h=no \
        ac_cv_header_resolv_h=no \
        "$OPENSSH_SRC/configure" \
            --build="$HOST_BUILD_TRIPLET" \
            --host="$host_triple" \
            --prefix=/usr \
            --sysconfdir=/etc/ssh \
            --libexecdir=/usr/libexec \
            --with-pid-dir=/var/run \
            --with-privsep-path=/var/empty \
            --with-privsep-user=daemon \
            --with-ssl-dir="$ssl_prefix" \
            --without-zlib \
            --without-pam \
            --without-libedit \
            --without-kerberos5 \
            --without-selinux \
            --without-audit \
            --without-ldns \
            --without-security-key-builtin \
            --with-sandbox=no \
            --disable-utmp \
            --disable-utmpx \
            --disable-wtmp \
            --disable-wtmpx \
            --disable-lastlog \
            --disable-strip

        # Avoid linking libresolv (not present in sysroot-amd64) by providing a
        # minimal getrrsetbyname/freerrset stub (only used when VerifyHostKeyDNS=yes).
        for _mf in Makefile openbsd-compat/Makefile; do
            sed 's/-lresolv//g' "$_mf" > "$_mf.tmp" && mv "$_mf.tmp" "$_mf"
        done
        cat > "$ssh_build/eden_rrset_stub.c" <<'EOF'
#include <stddef.h>
struct rrsetinfo;
int getrrsetbyname(const char *hostname, unsigned int rdclass,
                   unsigned int rdtype, unsigned int flags,
                   struct rrsetinfo **res) {
    (void)hostname; (void)rdclass; (void)rdtype; (void)flags;
    if (res) *res = NULL;
    return 2; /* ERRSET_FAIL */
}
void freerrset(struct rrsetinfo *rrset) {
    (void)rrset;
}
EOF
        mkdir -p "$ssh_build/openbsd-compat"
        /usr/bin/clang $cc_flags -c "$ssh_build/eden_rrset_stub.c" -o "$ssh_build/openbsd-compat/getrrsetbyname.o"

        echo "[openssh-$arch] Compiling OpenSSH ${OPENSSH_VER}..."
        make -j"$JOBS" sshd sshd-session sftp-server ssh scp sftp ssh-keygen ssh-keyscan ssh-add ssh-agent
        if grep -q "^sshd-auth:" Makefile 2>/dev/null; then
            make -j"$JOBS" sshd-auth
        fi
    )

    echo "[openssh-$arch] Staging binaries and config into $sysroot..."
    mkdir -p "$sysroot/usr/sbin" "$sysroot/usr/libexec" "$sysroot/usr/bin" \
             "$sysroot/etc/ssh" "$sysroot/var/empty"
    chmod 0755 "$sysroot/var/empty"

    install -m 0755 "$ssh_build/sshd" "$sysroot/usr/sbin/sshd"
    install -m 0755 "$ssh_build/sshd-session" "$sysroot/usr/libexec/sshd-session"
    if [ -f "$ssh_build/sshd-auth" ]; then
        install -m 0755 "$ssh_build/sshd-auth" "$sysroot/usr/libexec/sshd-auth"
    fi
    install -m 0755 "$ssh_build/sftp-server" "$sysroot/usr/libexec/sftp-server"
    for b in ssh scp sftp ssh-keygen ssh-keyscan ssh-add ssh-agent; do
        install -m 0755 "$ssh_build/$b" "$sysroot/usr/bin/$b"
    done

    if [ -f "$ROOT/etc/ssh/sshd_config" ]; then
        install -m 0644 "$ROOT/etc/ssh/sshd_config" "$sysroot/etc/ssh/sshd_config"
    fi

    echo "[openssh-$arch] Verifying lipo -archs and otool -L..."
    local staged=(
        "$sysroot/usr/sbin/sshd"
        "$sysroot/usr/libexec/sshd-session"
        "$sysroot/usr/libexec/sftp-server"
        "$sysroot/usr/bin/ssh"
        "$sysroot/usr/bin/scp"
        "$sysroot/usr/bin/sftp"
        "$sysroot/usr/bin/ssh-keygen"
        "$sysroot/usr/bin/ssh-keyscan"
    )
    if [ -f "$sysroot/usr/libexec/sshd-auth" ]; then
        staged+=("$sysroot/usr/libexec/sshd-auth")
    fi

    local b la deps dep
    for b in "${staged[@]}"; do
        la=$(lipo -archs "$b")
        if [ "$la" != "$clang_arch" ]; then
            echo "FAIL: $b lipo -archs=$la (expected $clang_arch)" >&2
            exit 1
        fi
        deps=$(otool -L "$b" | tail -n +2 | awk '{print $1}')
        for dep in $deps; do
            case "$dep" in
                /opt/homebrew/*|/usr/local/*)
                    echo "FAIL: $b links host path $dep" >&2
                    exit 1
                    ;;
            esac
            if [ ! -e "$sysroot$dep" ]; then
                echo "FAIL: $b links $dep which is missing from $sysroot" >&2
                exit 1
            fi
        done
        printf "  OK  %-40s arch=%-6s libs=%s\n" "${b#$sysroot}" "$la" "$(echo "$deps" | tr '\n' ' ')"
    done
}

fetch_sources

if [ "$ARCH_MODE" = "arm64" ] || [ "$ARCH_MODE" = "both" ]; then
    build_openssh_arch arm64
fi
if [ "$ARCH_MODE" = "amd64" ] || [ "$ARCH_MODE" = "both" ]; then
    build_openssh_arch amd64
fi

echo "=== build-openssh.sh DONE (arch=$ARCH_MODE) ==="
