#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
# build-xar.sh -- Reproducible out-of-tree dual-arch (arm64 + amd64) builder
# for upstream Apple OSS xar (BSD-3-Clause) -> /usr/lib/libxar.1.dylib.
#
# Links strictly against existing shared sysroot libraries:
#   /usr/lib/libz.1.dylib, /usr/lib/libbz2.1.0.dylib,
#   /usr/lib/liblzma.5.dylib, /usr/lib/libxml2.2.dylib, CommonCrypto (libSystem).
#
# Usage: tools/build-xar.sh [--arch arm64|amd64|both] [--clean]
set -euo pipefail

export PATH="/opt/homebrew/bin:/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin"

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd -P)
BUILD_ROOT=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
UPSTREAM_DIR="$BUILD_ROOT/upstream-src"
XAR_REPO_DIR="$UPSTREAM_DIR/xar"
XAR_SRC="$XAR_REPO_DIR/xar"
HOST_SDK=${HOST_SDK:-$(xcrun --show-sdk-path)}
PRIVATE_INC="$ROOT/Developer/EdenOS.sdk/usr/include/Private"
SDK_DIR="$BUILD_ROOT/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk"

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
        echo "[fetch] Cloning upstream Apple OSS xar (BSD-3-Clause)..."
        rm -rf "$XAR_REPO_DIR"
        git clone --depth 1 "$XAR_REPO" "$XAR_REPO_DIR"
    else
        echo "[fetch] Using cached upstream Apple OSS xar at $XAR_REPO_DIR"
    fi
}

verify_dylib() {
    local dylib="$1" want_arch="$2" want_id="$3"
    local got_arch got_id
    got_arch=$(lipo -archs "$dylib" 2>/dev/null || true)
    if [ "$got_arch" != "$want_arch" ]; then
        echo "FAIL: $dylib lipo -archs='$got_arch' expected='$want_arch'" >&2
        exit 1
    fi
    got_id=$(otool -D "$dylib" | tail -n 1)
    if [ "$got_id" != "$want_id" ]; then
        echo "FAIL: $dylib install_name='$got_id' expected='$want_id'" >&2
        exit 1
    fi
    if otool -L "$dylib" | grep -qE '/opt/homebrew|/usr/local'; then
        echo "FAIL: $dylib has forbidden /opt/homebrew or /usr/local linkage:" >&2
        otool -L "$dylib" >&2
        exit 1
    fi
    printf "  OK  %-55s arch=%s id=%s\n" "${dylib#$BUILD_ROOT/}" "$got_arch" "$got_id"
}

build_arch() {
    local arch="$1"
    local clang_arch extra_flags
    if [ "$arch" = "arm64" ]; then
        clang_arch="arm64"
        extra_flags=""
    else
        clang_arch="x86_64"
        extra_flags="-mno-avx -mno-avx2"
    fi

    local sysroot="$BUILD_ROOT/sysroot-${arch}"
    local out_dir="$BUILD_ROOT/xar-${arch}"
    local obj_dir="$out_dir/obj"
    local gen_inc="$out_dir/include"

    if [ "$CLEAN_BUILD" -eq 1 ]; then rm -rf "$out_dir"; fi
    mkdir -p "$obj_dir" "$gen_inc/xar"

    # Generate config.h for Darwin/EdenOS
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
#undef HAVE_LIBLZMA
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

    sed 's/@XAR_VERSION@/1.8dev/g' "$XAR_SRC/include/xar.h.in" > "$gen_inc/xar.h"
    cp -f "$gen_inc/xar.h" "$gen_inc/xar/xar.h"

    local cflags="-arch ${clang_arch} -isysroot ${HOST_SDK} -mmacosx-version-min=10.15 -O2 -fPIC ${extra_flags}"
    cflags="$cflags -Wno-deprecated-declarations -Wno-incompatible-pointer-types -Wno-int-conversion -Wno-implicit-function-declaration -Wno-unguarded-availability-new"
    cflags="$cflags -I${gen_inc} -I${XAR_SRC}/include -I${XAR_SRC}/lib"
    cflags="$cflags -I${PRIVATE_INC}"
    cflags="$cflags -I${sysroot}/usr/include -I${HOST_SDK}/usr/include/libxml2"

    local srcs=(
        archive.c arcmod.c b64.c bzxar.c darwinattr.c data.c ea.c err.c
        ext2.c fbsdattr.c filetree.c io.c lzmaxar.c linuxattr.c hash.c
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

    local dylib="$out_dir/libxar.1.dylib"
    clang -arch "$clang_arch" -isysroot "$HOST_SDK" -mmacosx-version-min=10.15 \
        -dynamiclib \
        -install_name /usr/lib/libxar.1.dylib \
        -compatibility_version 1.0.0 -current_version 1.3.0 \
        -o "$dylib" "${objs[@]}" \
        "$sysroot/usr/lib/libz.1.dylib" \
        "$sysroot/usr/lib/libbz2.1.0.dylib" \
        "$sysroot/usr/lib/libxml2.2.dylib"
    codesign -s - --force "$dylib"

    verify_dylib "$dylib" "$clang_arch" "/usr/lib/libxar.1.dylib"

    # Install into sysroot
    mkdir -p "$sysroot/usr/lib" "$sysroot/usr/include/xar"
    cp -f "$dylib" "$sysroot/usr/lib/libxar.1.dylib"
    ln -sf "libxar.1.dylib" "$sysroot/usr/lib/libxar.dylib"
    cp -f "$gen_inc/xar/xar.h" "$sysroot/usr/include/xar/xar.h"

    # Install headers & arm64 dylib into ravynOS SDK if present
    if [ -d "$SDK_DIR" ]; then
        mkdir -p "$SDK_DIR/usr/include/xar" "$SDK_DIR/usr/lib"
        cp -f "$gen_inc/xar/xar.h" "$SDK_DIR/usr/include/xar/xar.h"
        if [ "$arch" = "arm64" ]; then
            cp -f "$dylib" "$SDK_DIR/usr/lib/libxar.1.dylib"
            ln -sf "libxar.1.dylib" "$SDK_DIR/usr/lib/libxar.dylib"
        fi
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
