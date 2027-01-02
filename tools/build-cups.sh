#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
# build-cups.sh -- Reproducible out-of-tree dual-arch (arm64 + amd64) builder
# for upstream OpenPrinting CUPS 2.4.x (Apache-2.0) client library:
#   /usr/lib/libcups.2.dylib + /usr/lib/libcups.dylib + /usr/include/cups/*.h
#
# Cross-compiles only the libcups client library (skips cupsd/scheduler/
# manpages/ppdc) using EdenOS clang/ld64 + ccache, linking strictly against
# existing sysroot libraries (/usr/lib/libSystem.B.dylib, /usr/lib/libz.1.dylib,
# /usr/lib/libssl.3.dylib, /usr/lib/libcrypto.3.dylib, CoreFoundation).
#
# Usage: tools/build-cups.sh [--arch arm64|amd64|both] [--from-source] [--clean]
set -euo pipefail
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
BUILD_ROOT=$(CDPATH= cd -- "${BUILD_ROOT:-${EDEN_BUILD_DIR:-$ROOT/../build}}" && pwd -P)
. "$ROOT/tools/lib/prebuilt-cache.sh"

CUPS_TAG="v2.4.21"
CUPS_VER="2.4.21"
CUPS_REPO="https://github.com/OpenPrinting/cups.git"
UPSTREAM_DIR="$BUILD_ROOT/upstream-src"
CUPS_SRC="$UPSTREAM_DIR/cups"

HOST_SDK=${HOST_SDK:-$(eden_find_sdk)}
TOOLCHAIN="$BUILD_ROOT/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain"
if [ ! -x "$TOOLCHAIN/usr/bin/clang" ]; then
    TOOLCHAIN="$BUILD_ROOT/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain"
fi
EDEN_CC="$TOOLCHAIN/usr/bin/clang"
if [ ! -x "$EDEN_CC" ]; then
    echo "FAIL: EdenOS clang not found at $EDEN_CC" >&2
    exit 1
fi

CCACHE_BIN=""
if command -v ccache >/dev/null 2>&1; then
    CCACHE_BIN="$(command -v ccache)"
fi

JOBS=${JOBS:-$(sysctl -n hw.ncpu 2>/dev/null || echo 8)}
ARCH_MODE="both"
CLEAN_BUILD=0

while [ $# -gt 0 ]; do
    case "$1" in
        --arch)
            shift
            [ $# -gt 0 ] || { echo "usage: $0 [--arch arm64|amd64|x86_64|both] [--from-source] [--clean]" >&2; exit 2; }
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
        *)
            echo "usage: $0 [--arch arm64|amd64|x86_64|both] [--from-source] [--clean]" >&2
            exit 2
            ;;
    esac
    shift
done

case "$ARCH_MODE" in
    arm64|amd64) ARCHES="$ARCH_MODE" ;;
    x86_64)      ARCHES="amd64" ;;
    both)        ARCHES="arm64 amd64" ;;
    *)           echo "FAIL: unsupported --arch '$ARCH_MODE' (expected arm64|amd64|x86_64|both)" >&2; exit 2 ;;
esac

eden_sdk_for_arch() {
    if [ -n "${EDEN_SDKROOT:-}" ] && [ "$ARCH_MODE" != "both" ]; then
        echo "$EDEN_SDKROOT"
    elif [ "$1" = "amd64" ]; then
        sdk="$BUILD_ROOT/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-amd64.sdk"
        if [ -L "$sdk" ] || [ ! -d "$sdk/usr/include" ]; then
            echo "FAIL: amd64 SDK missing or symlinked at $sdk (refusing to fall back to arm64)" >&2
            exit 1
        fi
        echo "$sdk"
    elif [ -n "${EDEN_SDKROOT:-}" ] && [ "$ARCH_MODE" != "both" ]; then
        echo "$EDEN_SDKROOT"
    else
        (CDPATH= cd -P -- "$BUILD_ROOT/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-arm64.sdk/usr/include" 2>/dev/null && cd ../.. && pwd -P) ||
            echo "$BUILD_ROOT/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
    fi
}

sysroot_for_arch() {
    echo "$BUILD_ROOT/sysroot-$1"
}

fetch_source() {
    mkdir -p "$UPSTREAM_DIR"
    if [ ! -f "$CUPS_SRC/cups/ipp.c" ]; then
        echo "[fetch] Cloning OpenPrinting CUPS ${CUPS_TAG} (Apache-2.0)..."
        rm -rf "$CUPS_SRC"
        git clone --depth 1 --branch "$CUPS_TAG" "$CUPS_REPO" "$CUPS_SRC"
    else
        echo "[fetch] Using cached OpenPrinting CUPS at $CUPS_SRC"
    fi
}

verify_macho() {
    local bin="$1" arch="$2" want_id="$3"
    local got_id
    got_id=$(otool -D "$bin" | tail -n 1)
    if [ "$got_id" != "$want_id" ]; then
        echo "FAIL: $bin install_name='$got_id' expected='$want_id'" >&2
        exit 1
    fi
    sh "$ROOT/tools/fleet/verify-bin.sh" "$arch" "$bin"
    printf "  OK  %-55s arch=%s id=%s\n" "${bin#$BUILD_ROOT/}" "$arch" "$got_id"
}

PUBLIC_HEADERS=(
    array.h
    cups.h
    dir.h
    file.h
    http.h
    ipp.h
    language.h
    pwg.h
    raster.h
    transcode.h
    versioning.h
    adminutil.h
    backend.h
    ppd.h
    sidechannel.h
)

LIBCUPS_SRCS=(
    array.c
    auth.c
    clock.c
    debug.c
    dest.c
    dest-job.c
    dest-localization.c
    dest-options.c
    dir.c
    encode.c
    file.c
    getputfile.c
    globals.c
    hash.c
    http.c
    http-addr.c
    http-addrlist.c
    http-support.c
    ipp.c
    ipp-file.c
    ipp-vars.c
    ipp-support.c
    langprintf.c
    language.c
    md5.c
    md5passwd.c
    notify.c
    options.c
    pwg-media.c
    raster-error.c
    raster-stream.c
    raster-stubs.c
    request.c
    snprintf.c
    string.c
    tempfile.c
    thread.c
    tls.c
    transcode.c
    usersys.c
    util.c
    adminutil.c
    backchannel.c
    backend.c
    getdevices.c
    getifaddrs.c
    ppd.c
    ppd-attr.c
    ppd-cache.c
    ppd-conflicts.c
    ppd-custom.c
    ppd-emit.c
    ppd-localize.c
    ppd-mark.c
    ppd-page.c
    ppd-util.c
    raster-interpret.c
    raster-interstub.c
    sidechannel.c
    snmp.c
)

stage_arch() {
    local arch="$1"
    local stage_dir="$BUILD_ROOT/cups-${arch}/stage"
    local sysroot sdk_dir
    sysroot=$(sysroot_for_arch "$arch")
    sdk_dir=$(eden_sdk_for_arch "$arch")

    for dest in "$sysroot" "$sdk_dir"; do
        [ -d "$dest" ] || continue
        mkdir -p "$dest/usr/lib" "$dest/usr/include/cups"
        cp -f "$stage_dir/usr/lib/libcups.2.dylib" "$dest/usr/lib/libcups.2.dylib"
        chmod 0755 "$dest/usr/lib/libcups.2.dylib"
        ln -sfn "libcups.2.dylib" "$dest/usr/lib/libcups.dylib"
        cp -f "$stage_dir/usr/include/cups/"*.h "$dest/usr/include/cups/"
    done
}

build_arch() {
    local arch="$1"
    local clang_arch triple extra_flags sysroot sdk_dir
    if [ "$arch" = "arm64" ]; then
        clang_arch="arm64"
        triple="aarch64-apple-darwin"
        extra_flags=""
    else
        clang_arch="x86_64"
        triple="x86_64-apple-darwin"
        extra_flags="-march=penryn -mno-avx -mno-avx2 -mno-fma"
    fi

    sysroot=$(sysroot_for_arch "$arch")
    sdk_dir=$(eden_sdk_for_arch "$arch")
    local out_dir="$BUILD_ROOT/cups-${arch}"
    local obj_dir="$out_dir/obj"
    local gen_inc="$out_dir/gen-include"
    local stage_dir="$out_dir/stage"

    if [ "$CLEAN_BUILD" -eq 1 ]; then
        rm -rf "$out_dir"
    fi
    mkdir -p "$obj_dir" "$gen_inc" "$stage_dir/usr/lib" "$stage_dir/usr/include/cups"

    # Generate Darwin/EdenOS config.h for OpenPrinting CUPS 2.4.x client library.
    # Uses sysroot zlib + OpenSSL 3.x for TLS; disables daemon/PAM/mDNS/Security/SC.
    cat > "$gen_inc/config.h" <<EOF
#ifndef _CUPS_CONFIG_H_
#define _CUPS_CONFIG_H_

#define CUPS_SVERSION "CUPS v${CUPS_VER}"
#define CUPS_MINIMAL "CUPS/${CUPS_VER}"
#define CUPS_LITE 0

#define CUPS_DEFAULT_USER "lp"
#define CUPS_DEFAULT_GROUP "sys"
#define CUPS_DEFAULT_SYSTEM_GROUPS "sys root system"
#define CUPS_DEFAULT_PRINTOPERATOR_AUTH "@SYSTEM"
#define CUPS_DEFAULT_SYSTEM_AUTHKEY "system.print.admin"

#define CUPS_DEFAULT_CONFIG_FILE_PERM 0640
#define CUPS_DEFAULT_LOG_FILE_PERM 0644

#define CUPS_DEFAULT_LOG_LEVEL "warn"
#define CUPS_DEFAULT_ACCESS_LOG_LEVEL "actions"
#define CUPS_DEFAULT_MAX_LOG_SIZE "1m"
#define CUPS_DEFAULT_FATAL_ERRORS "config"

#define CUPS_DEFAULT_BROWSING 1
#define CUPS_DEFAULT_BROWSE_LOCAL_PROTOCOLS ""
#define CUPS_DEFAULT_DEFAULT_SHARED 1
#define CUPS_DEFAULT_IPP_PORT 631
#define CUPS_DEFAULT_PRINTCAP "/etc/printcap"
#define CUPS_DEFAULT_ERROR_POLICY "stop-printer"
#define CUPS_DEFAULT_PEER_CRED "on"
#define CUPS_DEFAULT_MAX_COPIES 9999
#define CUPS_DEFAULT_DOMAINSOCKET "/private/var/run/cupsd"
#define CUPS_DEFAULT_GSSSERVICENAME ""

#define CUPS_BINDIR "/usr/bin"
#define CUPS_CACHEDIR "/private/var/spool/cups/cache"
#define CUPS_DATADIR "/usr/share/cups"
#define CUPS_DOCROOT "/usr/share/doc/cups"
#define CUPS_LOCALEDIR "/usr/share/locale"
#define CUPS_LOGDIR "/private/var/log/cups"
#define CUPS_REQUESTS "/private/var/spool/cups"
#define CUPS_SBINDIR "/usr/sbin"
#define CUPS_SERVERBIN "/usr/libexec/cups"
#define CUPS_SERVERROOT "/private/etc/cups"
#define CUPS_STATEDIR "/private/var/run/cups"

#define HAVE_POSIX_SPAWN 1
#define HAVE_LIBZ 1
#define HAVE_INFLATECOPY 1
#define HAVE_LIBPAM 0
#define HAVE_STDINT_H 1
#define HAVE_LONG_LONG 1
#define CUPS_LLFMT "%lld"
#define CUPS_LLCAST (long long)
#define HAVE_STRTOLL 1
#define HAVE_STRDUP 1
#define HAVE_STRLCAT 1
#define HAVE_STRLCPY 1
#define HAVE_GETEUID 1
#define HAVE_SETPGID 1
#define HAVE_VSYSLOG 1
#define HAVE_SNPRINTF 1
#define HAVE_VSNPRINTF 1
#define HAVE_SIGACTION 1
#define HAVE_WAITPID 1
#define HAVE_WAIT3 1
#define HAVE_LANGINFO_H 1

#define HAVE_TLS 1
#define HAVE_OPENSSL 1

#define HAVE_SYS_IOCTL_H 1
#define HAVE_ST_GEN 1
#define HAVE_TM_GMTOFF 1
#define HAVE_TIMEGM 1
#define HAVE_RRESVPORT_AF 1
#define HAVE_GETADDRINFO 1
#define HAVE_GETNAMEINFO 1
#define HAVE_GETIFADDRS 1
#define HAVE_HSTRERROR 1
#define HAVE_SYS_SOCKIO_H 1
#define HAVE_STRUCT_SOCKADDR_SA_LEN 1
#define HAVE_PTHREAD_H 1
#define HAVE_COREFOUNDATION_H 1
#define HAVE_GETGROUPLIST 1
#define HAVE_POLL 1
#define HAVE_KQUEUE 1
#define HAVE_DLFCN_H 1
#define HAVE_SYS_PARAM_H 1
#define HAVE_SYS_UCRED_H 1
#define HAVE_ARC4RANDOM 1
#define CUPS_RAND() arc4random()
#define CUPS_SRAND(v)
#define HAVE_STATFS 1
#define HAVE_STATVFS 1
#define HAVE_SYS_MOUNT_H 1
#define HAVE_SYS_STATVFS_H 1
#define HAVE_ABS 1

#endif /* !_CUPS_CONFIG_H_ */
EOF

    local cc_cmd=("$EDEN_CC")
    if [ -n "$CCACHE_BIN" ]; then
        cc_cmd=("$CCACHE_BIN" "$EDEN_CC")
    fi

    local cflags=(
        -target "$triple"
        -arch "$clang_arch"
        -mmacosx-version-min=10.15
        -isysroot "$HOST_SDK"
        -O2
        -fPIC
        -fno-common
        -D_CUPS_SOURCE
        -Wno-deprecated-declarations
        -Wno-unused-function
        -Wno-unused-variable
        -Wno-unguarded-availability-new
        -I"$gen_inc"
        -I"$CUPS_SRC"
        -I"$CUPS_SRC/cups"
        -I"$sysroot/usr/include"
    )
    if [ -n "$extra_flags" ]; then
        # shellcheck disable=SC2206
        cflags+=($extra_flags)
    fi

    echo "[build] libcups.2.dylib (${arch} / ${clang_arch}, OpenPrinting CUPS ${CUPS_VER})..."
    local objs=()
    local pids=()
    local running=0

    for base in "${LIBCUPS_SRCS[@]}"; do
        local src="$CUPS_SRC/cups/$base"
        local obj="$obj_dir/${base%.c}.o"
        objs+=("$obj")
        "${cc_cmd[@]}" "${cflags[@]}" -c "$src" -o "$obj" &
        pids+=("$!")
        running=$((running + 1))
        if [ "$running" -ge "$JOBS" ]; then
            wait "${pids[0]}"
            pids=("${pids[@]:1}")
            running=$((running - 1))
        fi
    done
    for pid in "${pids[@]}"; do
        wait "$pid"
    done

    local dylib="$stage_dir/usr/lib/libcups.2.dylib"
    "$EDEN_CC" \
        -target "$triple" \
        -arch "$clang_arch" \
        -mmacosx-version-min=10.15 \
        -isysroot "$sysroot" \
        -dynamiclib \
        -install_name /usr/lib/libcups.2.dylib \
        -compatibility_version 2.0.0 \
        -current_version 2.14.0 \
        -o "$dylib" \
        "${objs[@]}" \
        "$sysroot/usr/lib/libz.1.dylib" \
        "$sysroot/usr/lib/libssl.3.dylib" \
        "$sysroot/usr/lib/libcrypto.3.dylib" \
        -F"$sysroot/System/Library/Frameworks" \
        -framework CoreFoundation

    codesign -s - --force "$dylib" >/dev/null 2>&1 || true

    for h in "${PUBLIC_HEADERS[@]}"; do
        cp -f "$CUPS_SRC/cups/$h" "$stage_dir/usr/include/cups/$h"
    done

    verify_macho "$dylib" "$arch" "/usr/lib/libcups.2.dylib"

    stage_arch "$arch"
}

RECIPE=$(prebuilt_recipe_hash "@$ROOT/tools/build-cups.sh" "cups-$CUPS_TAG")
pkg_name() { prebuilt_pkg_name cups "$CUPS_VER" "$1" "$RECIPE"; }

prebuilt_restore_arches "$BUILD_ROOT" pkg_name $ARCHES
if [ -n "$PREBUILT_TODO" ]; then
    fetch_source
fi
for arch in $ARCHES; do
    case " $PREBUILT_TODO " in
        *" $arch "*)
            build_arch "$arch"
            prebuilt_pack_paths "$(pkg_name "$arch")" "$BUILD_ROOT" "cups-$arch/stage"
            ;;
        *)
            stage_arch "$arch"
            ;;
    esac
done

echo "PASS: build-cups.sh (${ARCH_MODE}) completed."
