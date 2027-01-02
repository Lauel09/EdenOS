#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
# build-lcms2.sh -- Dual-arch (arm64 + amd64) cross-builder for upstream
# LittleCMS 2 (MIT) in contrib/lcms2/.
#
# Outputs:
#   ../build/lcms2-{arm64,amd64}/lib/liblcms2.a       (hidden visibility for static embed)
#   ../build/lcms2-{arm64,amd64}/lib/liblcms2.2.dylib
#   ../build/lcms2-{arm64,amd64}/include/lcms2*.h
#   ../build/sysroot-{arm64,amd64}/usr/lib/liblcms2.2.dylib
#   ../build/sysroot-{arm64,amd64}/usr/lib/liblcms2.dylib -> liblcms2.2.dylib
#   ../build/sysroot-{arm64,amd64}/usr/lib/liblcms2.a
#   ../build/sysroot-{arm64,amd64}/usr/include/lcms2*.h
#
# Usage: contrib/lcms2/build-lcms2.sh [--arch arm64|amd64|both] [--clean]
set -euo pipefail

export PATH="/opt/homebrew/bin:/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin"

LCMS_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
ROOT=$(CDPATH= cd -- "$LCMS_DIR/../.." && pwd -P)
BUILD_ROOT=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
HOST_SDK=${HOST_SDK:-$(xcrun --show-sdk-path)}

ARCH_MODE="both"
CLEAN_BUILD=0

while [ $# -gt 0 ]; do
    case "$1" in
        --arch)
            shift
            ARCH_MODE="$1"
            ;;
        --arch=*)
            ARCH_MODE="${1#--arch=}"
            ;;
        --clean)
            CLEAN_BUILD=1
            ;;
        *)
            echo "Usage: $0 [--arch arm64|amd64|both] [--clean]" >&2
            exit 2
            ;;
    esac
    shift
done

case "$ARCH_MODE" in
    arm64) ARCHES="arm64" ;;
    amd64) ARCHES="amd64" ;;
    both)  ARCHES="arm64 amd64" ;;
    *) echo "FAIL: unsupported --arch '$ARCH_MODE'" >&2; exit 2 ;;
esac

SRCS=(
    cmsalpha.c cmscam02.c cmscgats.c cmscnvrt.c cmserr.c cmsgamma.c
    cmsgmt.c cmshalf.c cmsintrp.c cmsio0.c cmsio1.c cmslut.c
    cmsmd5.c cmsmtrx.c cmsnamed.c cmsopt.c cmspack.c cmspcs.c
    cmsplugin.c cmsps2.c cmssamp.c cmssm.c cmstypes.c cmsvirt.c
    cmswtpnt.c cmsxform.c
)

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

    local sysroot="$BUILD_ROOT/sysroot-$arch"
    local out="$BUILD_ROOT/lcms2-$arch"
    local obj_static="$out/obj-static"
    local obj_dylib="$out/obj-dylib"

    if [ "$CLEAN_BUILD" -eq 1 ]; then
        rm -rf "$out"
    fi
    mkdir -p "$out/lib" "$out/include" "$obj_static" "$obj_dylib"

    local arch_sdk
    if [ -n "${EDEN_SDKROOT:-}" ] && [ -d "${EDEN_SDKROOT}/usr/include/machine" ]; then
        arch_sdk="$EDEN_SDKROOT"
    elif [ "$arch" = "arm64" ]; then
        arch_sdk="$( (CDPATH= cd -P -- "$BUILD_ROOT/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-arm64.sdk/usr/include" 2>/dev/null && cd ../.. && pwd -P) || echo "$BUILD_ROOT/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk")"
    else
        arch_sdk="$BUILD_ROOT/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-amd64.sdk"
        if [ -L "$arch_sdk" ] || [ ! -d "$arch_sdk/usr/include/machine" ]; then
            echo "FAIL: amd64 SDK missing or symlinked at $arch_sdk (refusing to fall back to arm64)" >&2
            exit 1
        fi
    fi

    local sdk_flag="$HOST_SDK"
    if [ -d "$arch_sdk/usr/include/machine" ]; then
        sdk_flag="$arch_sdk"
    fi

    local base_cflags="-arch ${clang_arch} -isysroot ${sdk_flag} -mmacosx-version-min=11.0 -O2 -fPIC -DCMS_NO_REGISTER_KEYWORD=1 -I${LCMS_DIR}/include -I${LCMS_DIR}/src ${extra_flags}"

    echo "[build] lcms2 2.17 (${arch} / ${clang_arch})..."
    local static_objs=()
    local dylib_objs=()
    for f in "${SRCS[@]}"; do
        local src="$LCMS_DIR/src/$f"
        local o_s="$obj_static/${f%.c}.o"
        local o_d="$obj_dylib/${f%.c}.o"
        /usr/bin/clang $base_cflags -fvisibility=hidden -c "$src" -o "$o_s"
        /usr/bin/clang $base_cflags -c "$src" -o "$o_d"
        static_objs+=("$o_s")
        dylib_objs+=("$o_d")
    done

    # Static archive (hidden visibility for clean embedding into ColorSync.framework)
    rm -f "$out/lib/liblcms2.a"
    ar rcs "$out/lib/liblcms2.a" "${static_objs[@]}"
    ranlib "$out/lib/liblcms2.a"

    # Shared library (/usr/lib/liblcms2.2.dylib)
    /usr/bin/clang -arch "${clang_arch}" -dynamiclib \
        -Wl,-syslibroot,"$sysroot" \
        -L"$sysroot/usr/lib" -L"$sysroot/usr/lib/system" \
        -Wl,-install_name,/usr/lib/liblcms2.2.dylib \
        -Wl,-compatibility_version,3.0.0 \
        -Wl,-current_version,3.17.0 \
        "${dylib_objs[@]}" -lSystem \
        -o "$out/lib/liblcms2.2.dylib"

    cp -f "$LCMS_DIR/include/lcms2.h" "$LCMS_DIR/include/lcms2_plugin.h" "$out/include/"

    # Stage into sysroot
    mkdir -p "$sysroot/usr/lib" "$sysroot/usr/include"
    cp -f "$out/lib/liblcms2.2.dylib" "$sysroot/usr/lib/liblcms2.2.dylib"
    ln -sfn liblcms2.2.dylib "$sysroot/usr/lib/liblcms2.dylib"
    cp -f "$out/lib/liblcms2.a" "$sysroot/usr/lib/liblcms2.a"
    cp -f "$LCMS_DIR/include/lcms2.h" "$LCMS_DIR/include/lcms2_plugin.h" "$sysroot/usr/include/"

    # Verify hygiene
    local got_s got_d got_id leaks
    got_s=$(lipo -archs "$sysroot/usr/lib/liblcms2.a")
    got_d=$(lipo -archs "$sysroot/usr/lib/liblcms2.2.dylib")
    got_id=$(otool -D "$sysroot/usr/lib/liblcms2.2.dylib" | tail -n 1)
    leaks=$(otool -L "$sysroot/usr/lib/liblcms2.2.dylib" | tail -n +2 | grep -E '/opt/homebrew|/usr/local|/Users/' || true)

    [ "$got_s" = "$clang_arch" ] || { echo "FAIL: liblcms2.a arch=$got_s want=$clang_arch" >&2; exit 1; }
    [ "$got_d" = "$clang_arch" ] || { echo "FAIL: liblcms2.2.dylib arch=$got_d want=$clang_arch" >&2; exit 1; }
    [ "$got_id" = "/usr/lib/liblcms2.2.dylib" ] || { echo "FAIL: bad install_name=$got_id" >&2; exit 1; }
    [ -z "$leaks" ] || { echo "FAIL: host leak in liblcms2.2.dylib: $leaks" >&2; exit 1; }
    printf "  OK  [%s] liblcms2.a (%s), liblcms2.2.dylib (%s, %s)\n" "$arch" "$got_s" "$got_d" "$got_id"
}

for a in $ARCHES; do
    build_arch "$a"
done
