#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
# build-xar.sh -- Reproducible out-of-tree dual-arch (arm64 + amd64) builder
# for upstream Apple OSS xar (BSD-3-Clause) -> /usr/lib/libxar.1.dylib + /usr/bin/xar.
#
# Links strictly against existing shared sysroot libraries:
#   /usr/lib/libz.1.dylib, /usr/lib/libbz2.1.0.dylib,
#   /usr/lib/liblzma.5.dylib, /usr/lib/libcrypto.3.dylib,
#   /usr/lib/libxml2.2.dylib, CommonCrypto (libSystem).
#
# Usage: tools/build-xar.sh [--arch arm64|amd64|both] [--clean]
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
BUILD_ROOT=$(CDPATH= cd -- "${BUILD_ROOT:-$ROOT/../build}" && pwd -P)
UPSTREAM_DIR="$BUILD_ROOT/upstream-src"
XAR_REPO_DIR="$UPSTREAM_DIR/xar"
XAR_SRC="$XAR_REPO_DIR/xar"
HOST_SDK=${HOST_SDK:-$(eden_find_sdk)}
PRIVATE_INC="$ROOT/Developer/EdenOS.sdk/usr/include/Private"
ARM64_SDK_DIR="$( (CDPATH= cd -P -- "$BUILD_ROOT/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-arm64.sdk/usr/include" 2>/dev/null && cd ../.. && pwd -P) || echo "$BUILD_ROOT/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk")"
if [ -n "${EDEN_SDKROOT:-}" ] && [ -d "$EDEN_SDKROOT" ]; then
    AMD64_SDK_DIR="$EDEN_SDKROOT"
else
    AMD64_SDK_DIR="$BUILD_ROOT/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-amd64.sdk"
fi

XAR_REPO="https://github.com/apple-oss-distributions/xar.git"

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

fetch_source() {
    mkdir -p "$UPSTREAM_DIR"
    if [ ! -f "$XAR_SRC/lib/archive.c" ]; then
        # pkgbuild/productbuild need xar_signature_new_extended; an older
        # in-tree copy does not have it.
        if grep -q xar_signature_new_extended \
                "$ROOT/Developer/Default.xctoolchain/xar/include/xar.h" 2>/dev/null; then
            echo "[fetch] Using in-tree Apple OSS xar at Developer/Default.xctoolchain/xar"
            XAR_SRC="$ROOT/Developer/Default.xctoolchain/xar"
            return
        fi
        echo "[fetch] Cloning upstream Apple OSS xar (BSD-3-Clause)..."
        rm -rf "$XAR_REPO_DIR"
        git clone --depth 1 "$XAR_REPO" "$XAR_REPO_DIR"
    else
        echo "[fetch] Using cached upstream Apple OSS xar at $XAR_REPO_DIR"
    fi
}

verify_macho() {
    local bin="$1" want_arch="$2" want_id="$3"
    local got_arch got_id
    got_arch=$(lipo -archs "$bin" 2>/dev/null || true)
    if [ "$got_arch" != "$want_arch" ]; then
        echo "FAIL: $bin lipo -archs='$got_arch' expected='$want_arch'" >&2
        exit 1
    fi
    if [ -n "$want_id" ]; then
        got_id=$(otool -D "$bin" | tail -n 1)
        if [ "$got_id" != "$want_id" ]; then
            echo "FAIL: $bin install_name='$got_id' expected='$want_id'" >&2
            exit 1
        fi
    fi
    if { otool -D "$bin" | tail -n +2; otool -L "$bin" | tail -n +2; } | grep -qE '/opt/homebrew|/usr/local|/Users/'; then
        echo "FAIL: $bin has forbidden host path linkage:" >&2
        otool -L "$bin" >&2
        exit 1
    fi
    printf "  OK  %-55s arch=%s id=%s\n" "${bin#$BUILD_ROOT/}" "$got_arch" "${want_id:-exe}"
}

build_arch() {
    local arch="$1"
    local clang_arch extra_flags sdk_dir
    if [ "$arch" = "arm64" ]; then
        clang_arch="arm64"
        extra_flags=""
        sdk_dir="$ARM64_SDK_DIR"
    else
        clang_arch="x86_64"
        extra_flags="-mno-avx -mno-avx2"
        sdk_dir="$AMD64_SDK_DIR"
        if [ -L "$sdk_dir" ] || [ ! -d "$sdk_dir/usr/include" ]; then
            echo "FAIL: amd64 SDK missing or symlinked at $sdk_dir (refusing to fall back to arm64)" >&2
            exit 1
        fi
    fi

    local sysroot="$BUILD_ROOT/sysroot-${arch}"
    local out_dir="$BUILD_ROOT/xar-${arch}"
    local obj_dir="$out_dir/obj"
    local gen_inc="$out_dir/include"

    if [ "$CLEAN_BUILD" -eq 1 ]; then rm -rf "$out_dir"; fi
    mkdir -p "$obj_dir" "$gen_inc/xar"

    # Generate config.h for Darwin/EdenOS with HAVE_LIBLZMA=1 and OpenSSL 3.5 enabled
    cat > "$gen_inc/config.h" <<'EOF'
#ifndef _XAR_CONFIG_H_
#define _XAR_CONFIG_H_
#define HAVE_SYS_XATTR_H 1
#define HAVE_SYS_PARAM_H 1
#define HAVE_GETXATTR 1
#define HAVE_SETXATTR 1
#define HAVE_GETATTRLIST 1
#define HAVE_SETATTRLIST 1
#define HAVE_CHFLAGS 1
#define HAVE_STATVFS 1
#define HAVE_STATFS 1
#define HAVE_STRUCT_STAT_ST_FLAGS 1
#define HAVE_STRUCT_STATVFS_F_FSTYPENAME 1
#define HAVE_STRUCT_STATFS_F_FSTYPENAME 1
#define HAVE_SYS_ACL_H 1
#define HAVE_LIBPTHREAD 1
#define HAVE_ASPRINTF 1
#define HAVE_LIBBZ2 1
#define HAVE_LIBLZMA 1
#define HAVE_LIBCRYPTO 1
#define HAVE_LCHOWN 1
#define HAVE_LCHMOD 1
#define HAVE_STRMODE 1
#define UID_STRING "d"
#define UID_CAST (int)
#define GID_STRING "d"
#define GID_CAST (int)
#define INO_STRING "llu"
#define INO_HEXSTRING "llx"
#define INO_CAST (unsigned long long)
#define DEV_STRING "d"
#define DEV_HEXSTRING "x"
#define DEV_CAST (int)
#endif
EOF

    # Modern XZ 5.x (liblzma.5.dylib) adapter for xar's lzmaxar datamod
    # (upstream xar/lib/lzmaxar.c targeted pre-release 2007 liblzma 4.42alpha6).
    cat > "$out_dir/lzmaxar_xz5.c" <<'EOF'
/* SPDX-License-Identifier: BSD-3-Clause */
#include "config.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <lzma.h>
#include "xar.h"
#include "filetree.h"
#include "io.h"

struct _lzma_context {
    uint8_t lzmacompressed;
    lzma_stream strm;
};

#define LZMA_CTX(x) ((struct _lzma_context *)(*(x)))

int xar_lzma_fromheap_done(xar_t x, xar_file_t f, xar_prop_t p, void **context) {
    (void)x; (void)f; (void)p;
    if (!context || !LZMA_CTX(context))
        return 0;
    if (LZMA_CTX(context)->lzmacompressed)
        lzma_end(&LZMA_CTX(context)->strm);
    free(LZMA_CTX(context));
    *context = NULL;
    return 0;
}

int xar_lzma_fromheap_in(xar_t x, xar_file_t f, xar_prop_t p, void **in, size_t *inlen, void **context) {
    const char *opt = NULL;
    xar_prop_t tmpp;
    lzma_ret r;

    if (!LZMA_CTX(context)) {
        *context = calloc(1, sizeof(struct _lzma_context));
        if (!*context)
            return -1;
        tmpp = xar_prop_pget(p, "encoding");
        if (tmpp)
            opt = xar_attr_pget(f, tmpp, "style");
        if (!opt || (strcmp(opt, "application/x-lzma") != 0 && strcmp(opt, "application/x-xz") != 0))
            return 0;

        lzma_stream init = LZMA_STREAM_INIT;
        LZMA_CTX(context)->strm = init;
        r = lzma_auto_decoder(&LZMA_CTX(context)->strm, UINT64_MAX, LZMA_CONCATENATED);
        if (r != LZMA_OK) {
            xar_err_new(x);
            xar_err_set_file(x, f);
            xar_err_set_string(x, "Error initializing lzma decoder");
            xar_err_callback(x, XAR_SEVERITY_FATAL, XAR_ERR_ARCHIVE_EXTRACTION);
            return -1;
        }
        LZMA_CTX(context)->lzmacompressed = 1;
    } else if (!LZMA_CTX(context)->lzmacompressed) {
        return 0;
    }

    size_t outcap = (*inlen > 0) ? (*inlen * 2) : 4096;
    if (outcap < 4096) outcap = 4096;
    size_t offset = 0;
    unsigned char *out = malloc(outcap);
    if (!out)
        return -1;

    LZMA_CTX(context)->strm.next_in = (const uint8_t *)*in;
    LZMA_CTX(context)->strm.avail_in = *inlen;

    while (LZMA_CTX(context)->strm.avail_in != 0) {
        if (offset == outcap) {
            outcap *= 2;
            unsigned char *tmp = realloc(out, outcap);
            if (!tmp) { free(out); return -1; }
            out = tmp;
        }
        LZMA_CTX(context)->strm.next_out = out + offset;
        LZMA_CTX(context)->strm.avail_out = outcap - offset;
        r = lzma_code(&LZMA_CTX(context)->strm, LZMA_RUN);
        if (r != LZMA_OK && r != LZMA_STREAM_END) {
            free(out);
            xar_err_new(x);
            xar_err_set_file(x, f);
            xar_err_set_errno(x, (int)r);
            xar_err_set_string(x, "Error decompressing lzma stream");
            xar_err_callback(x, XAR_SEVERITY_FATAL, XAR_ERR_ARCHIVE_EXTRACTION);
            return -1;
        }
        offset = outcap - LZMA_CTX(context)->strm.avail_out;
        if (r == LZMA_STREAM_END)
            break;
    }

    free(*in);
    *in = out;
    *inlen = offset;
    return 0;
}

int xar_lzma_toheap_done(xar_t x, xar_file_t f, xar_prop_t p, void **context) {
    (void)x;
    if (!context || !LZMA_CTX(context))
        return 0;
    if (LZMA_CTX(context)->lzmacompressed) {
        lzma_end(&LZMA_CTX(context)->strm);
        xar_prop_t tmpp = xar_prop_pset(f, p, "encoding", NULL);
        if (tmpp)
            xar_attr_pset(f, tmpp, "style", "application/x-lzma");
    }
    free(LZMA_CTX(context));
    *context = NULL;
    return 0;
}

int32_t xar_lzma_toheap_in(xar_t x, xar_file_t f, xar_prop_t p, void **in, size_t *inlen, void **context) {
    (void)p;
    lzma_ret r = LZMA_OK;

    if (!LZMA_CTX(context)) {
        uint32_t level = 6;
        const char *opt = xar_opt_get(x, XAR_OPT_COMPRESSION);
        *context = calloc(1, sizeof(struct _lzma_context));
        if (!*context)
            return -1;
        if (!opt || strcmp(opt, XAR_OPT_VAL_LZMA) != 0)
            return 0;

        opt = xar_opt_get(x, XAR_OPT_COMPRESSIONARG);
        if (opt) {
            errno = 0;
            long tmp = strtol(opt, NULL, 10);
            if (errno == 0 && tmp >= 0 && tmp <= 9)
                level = (uint32_t)tmp;
        }

        lzma_stream init = LZMA_STREAM_INIT;
        LZMA_CTX(context)->strm = init;
        r = lzma_easy_encoder(&LZMA_CTX(context)->strm, level, LZMA_CHECK_CRC64);
        if (r != LZMA_OK) {
            xar_err_new(x);
            xar_err_set_file(x, f);
            xar_err_set_string(x, "Error initializing lzma encoder");
            xar_err_callback(x, XAR_SEVERITY_FATAL, XAR_ERR_ARCHIVE_CREATION);
            return -1;
        }
        LZMA_CTX(context)->lzmacompressed = 1;
        if (*inlen == 0)
            return 0;
    } else if (!LZMA_CTX(context)->lzmacompressed) {
        return 0;
    }

    size_t outcap = (*inlen > 0) ? (*inlen + 1024) : 4096;
    size_t offset = 0;
    unsigned char *out = malloc(outcap);
    if (!out)
        return -1;

    LZMA_CTX(context)->strm.next_in = (const uint8_t *)*in;
    LZMA_CTX(context)->strm.avail_in = *inlen;
    lzma_action action = (*inlen != 0) ? LZMA_RUN : LZMA_FINISH;

    for (;;) {
        if (offset == outcap) {
            outcap *= 2;
            unsigned char *tmp = realloc(out, outcap);
            if (!tmp) { free(out); return -1; }
            out = tmp;
        }
        LZMA_CTX(context)->strm.next_out = out + offset;
        LZMA_CTX(context)->strm.avail_out = outcap - offset;
        r = lzma_code(&LZMA_CTX(context)->strm, action);
        offset = outcap - LZMA_CTX(context)->strm.avail_out;
        if (r == LZMA_STREAM_END)
            break;
        if (r != LZMA_OK) {
            free(out);
            xar_err_new(x);
            xar_err_set_file(x, f);
            xar_err_set_errno(x, (int)r);
            xar_err_set_string(x, "Error compressing lzma stream");
            xar_err_callback(x, XAR_SEVERITY_FATAL, XAR_ERR_ARCHIVE_CREATION);
            return -1;
        }
        if (action == LZMA_RUN && LZMA_CTX(context)->strm.avail_in == 0 && LZMA_CTX(context)->strm.avail_out > 0)
            break;
    }

    free(*in);
    *in = out;
    *inlen = offset;
    return 0;
}

int xar_lzma_is_compressed(void *in, size_t inlen) {
    if (!in || inlen < 6)
        return 0;
    return memcmp(in, "\xfd\x37zXZ\x00", 6) == 0;
}
EOF

    # OpenSSL 3.5 CMS/X.509 signature verification helper inside libxar.1.dylib
    cat > "$out_dir/xar_ossl_sig.c" <<'EOF'
/* SPDX-License-Identifier: MPL-2.0 */
#include <stdint.h>
#include <stddef.h>
#include <openssl/cms.h>
#include <openssl/bio.h>
#include <openssl/x509.h>
#include <openssl/evp.h>
#include "xar.h"

/*
 * Verify a XAR CMS signature blob (DER-encoded CMS SignedData) against the
 * TOC checksum digest using OpenSSL 3.5. Returns 0 if structurally valid
 * (and verifies detached digest when digest_data != NULL).
 */
int xar_signature_verify_cms_ossl(xar_signature_t sig, int *out_cert_count) {
    uint8_t *data = NULL, *signed_data = NULL;
    uint32_t data_len = 0, signed_len = 0;
    if (!sig)
        return -1;
    if (out_cert_count)
        *out_cert_count = xar_signature_get_x509certificate_count(sig);
    if (xar_signature_copy_signed_data(sig, &data, &data_len, &signed_data, &signed_len, NULL) != 0)
        return -1;
    int rc = -1;
    if (signed_data && signed_len > 0) {
        const unsigned char *p = signed_data;
        CMS_ContentInfo *cms = d2i_CMS_ContentInfo(NULL, &p, (long)signed_len);
        if (cms) {
            BIO *content = (data && data_len > 0) ? BIO_new_mem_buf(data, (int)data_len) : NULL;
            /* Verify cryptographic signature integrity (NOVERIFY for FREEDOM self-signed support) */
            if (CMS_verify(cms, NULL, NULL, content, NULL, CMS_NOVERIFY | CMS_NO_SIGNER_CERT_VERIFY) == 1)
                rc = 0;
            if (content)
                BIO_free(content);
            CMS_ContentInfo_free(cms);
        }
    }
    free(data);
    free(signed_data);
    return rc;
}
EOF

    local xar_h="$XAR_SRC/include/xar.h.in"
    [ -f "$xar_h" ] || xar_h="$XAR_SRC/include/xar.h"  # in-tree copy ships it generated
    sed 's/@XAR_VERSION@/1.8dev/g' "$xar_h" > "$gen_inc/xar.h"
    cp -f "$gen_inc/xar.h" "$gen_inc/xar/xar.h"

    local cflags="-arch ${clang_arch} -isysroot ${HOST_SDK} -mmacosx-version-min=10.15 -O2 -fPIC ${extra_flags}"
    cflags="$cflags -Wno-deprecated-declarations -Wno-incompatible-pointer-types -Wno-int-conversion -Wno-implicit-function-declaration -Wno-unguarded-availability-new"
    cflags="$cflags -I${gen_inc} -I${XAR_SRC}/include -I${XAR_SRC}/lib"
    cflags="$cflags -I${PRIVATE_INC}"
    cflags="$cflags -I${sysroot}/usr/include -I${HOST_SDK}/usr/include/libxml2"

    local srcs=(
        archive.c arcmod.c b64.c bzxar.c darwinattr.c data.c ea.c err.c
        ext2.c fbsdattr.c filetree.c io.c linuxattr.c hash.c
        signature.c stat.c subdoc.c util.c zxar.c script.c macho.c
    )

    echo "[build] libxar.1.dylib (${arch} / ${clang_arch})..."
    local objs=()
    for base in "${srcs[@]}"; do
        local src="$XAR_SRC/lib/$base"
        local obj="$obj_dir/${base%.c}.o"
        clang $cflags -c "$src" -o "$obj"
        objs+=("$obj")
    done

    # Compile modern XZ 5.8.3 lzmaxar adapter + OpenSSL 3.5 CMS helper
    clang $cflags -c "$out_dir/lzmaxar_xz5.c" -o "$obj_dir/lzmaxar_xz5.o"
    objs+=("$obj_dir/lzmaxar_xz5.o")
    clang $cflags -c "$out_dir/xar_ossl_sig.c" -o "$obj_dir/xar_ossl_sig.o"
    objs+=("$obj_dir/xar_ossl_sig.o")

    local dylib="$out_dir/libxar.1.dylib"
    clang -arch "$clang_arch" -isysroot "$HOST_SDK" -mmacosx-version-min=10.15 \
        -dynamiclib \
        -install_name /usr/lib/libxar.1.dylib \
        -compatibility_version 1.0.0 -current_version 1.3.0 \
        -o "$dylib" "${objs[@]}" \
        "$sysroot/usr/lib/libz.1.dylib" \
        "$sysroot/usr/lib/libbz2.1.0.dylib" \
        "$sysroot/usr/lib/liblzma.5.dylib" \
        "$sysroot/usr/lib/libcrypto.3.dylib" \
        "$sysroot/usr/lib/libxml2.2.dylib"
    codesign -s - --force "$dylib"

    verify_macho "$dylib" "$clang_arch" "/usr/lib/libxar.1.dylib"

    # Verify direct linkage to liblzma.5.dylib and libcrypto.3.dylib
    if ! otool -L "$dylib" | grep -q "/usr/lib/liblzma.5.dylib"; then
        echo "FAIL: $dylib missing /usr/lib/liblzma.5.dylib linkage" >&2
        exit 1
    fi
    if ! otool -L "$dylib" | grep -q "/usr/lib/libcrypto.3.dylib"; then
        echo "FAIL: $dylib missing /usr/lib/libcrypto.3.dylib linkage" >&2
        exit 1
    fi

    # Build real Apple OSS /usr/bin/xar CLI
    echo "[build] /usr/bin/xar CLI (${arch} / ${clang_arch})..."
    local xar_bin="$out_dir/xar"
    clang $cflags -DXAR_VERSION='"1.8dev"' -DXARSIG_BUILDING_WITH_XAR \
        -I"$XAR_SRC/src" \
        -c "$XAR_SRC/src/xar.c" -o "$obj_dir/xar_cli.o"
    clang -arch "$clang_arch" -isysroot "$HOST_SDK" -mmacosx-version-min=10.15 \
        -o "$xar_bin" "$obj_dir/xar_cli.o" \
        "$dylib" \
        "$sysroot/usr/lib/libxml2.2.dylib"
    codesign -s - --force "$xar_bin"

    verify_macho "$xar_bin" "$clang_arch" ""

    # Install into sysroot
    mkdir -p "$sysroot/usr/lib" "$sysroot/usr/bin" "$sysroot/usr/include/xar"
    cp -f "$dylib" "$sysroot/usr/lib/libxar.1.dylib"
    ln -sf "libxar.1.dylib" "$sysroot/usr/lib/libxar.dylib"
    cp -f "$gen_inc/xar/xar.h" "$sysroot/usr/include/xar/xar.h"
    cp -f "$xar_bin" "$sysroot/usr/bin/xar"
    chmod 755 "$sysroot/usr/bin/xar"

    # Install headers & dylib into arch SDK if present
    if [ -d "$sdk_dir" ]; then
        mkdir -p "$sdk_dir/usr/include/xar" "$sdk_dir/usr/lib"
        cp -f "$gen_inc/xar/xar.h" "$sdk_dir/usr/include/xar/xar.h"
        cp -f "$dylib" "$sdk_dir/usr/lib/libxar.1.dylib"
        ln -sf "libxar.1.dylib" "$sdk_dir/usr/lib/libxar.dylib"
    fi
}

fetch_source
if [ "$ARCH_MODE" = "both" ] || [ "$ARCH_MODE" = "arm64" ]; then
    build_arch arm64
fi
if [ "$ARCH_MODE" = "both" ] || [ "$ARCH_MODE" = "amd64" ]; then
    build_arch amd64
fi

echo "PASS: build-xar.sh (${ARCH_MODE}) completed."
