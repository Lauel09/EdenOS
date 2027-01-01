#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# build-pdfkit.sh — Reproducible dual-arch (arm64 + amd64) standalone builder,
# sysroot stager, and binary/AVX hygiene auditor for EdenOS P8-IMG-2:
#   /System/Library/Frameworks/PDFKit.framework (backed by /usr/lib/libpdfium.dylib)
#
# Usage:
#   sh tools/build-pdfkit.sh [--arch arm64|amd64|both]

set -eu
. "$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)/lib/toolchain-env.sh"

BREW_PREFIX="${HOMEBREW_PREFIX:-}"
if [ -z "$BREW_PREFIX" ]; then
    if command -v brew >/dev/null 2>&1; then
        BREW_PREFIX=$(brew --prefix 2>/dev/null || true)
    elif [ -x /opt/homebrew/bin/brew ]; then # probe
        BREW_PREFIX=$(/opt/homebrew/bin/brew --prefix 2>/dev/null || true)
    elif [ -x /usr/local/bin/brew ]; then
        BREW_PREFIX=$(/usr/local/bin/brew --prefix 2>/dev/null || true)
    fi
fi
_extra_path=""
[ -n "$BREW_PREFIX" ] && [ -d "$BREW_PREFIX/bin" ] && _extra_path="${_extra_path:+$_extra_path:}$BREW_PREFIX/bin"
[ -d /usr/local/bin ] && _extra_path="${_extra_path:+$_extra_path:}/usr/local/bin"
export PATH="${_extra_path:+$_extra_path:}${PATH:-/usr/bin:/bin:/usr/sbin:/sbin}:/usr/bin:/bin:/usr/sbin:/sbin"

ARCH_MODE="both"
while [ $# -gt 0 ]; do
    case "$1" in
        --arch)
            shift
            [ $# -gt 0 ] || { echo "FAIL: --arch requires arm64|amd64|both" >&2; exit 2; }
            ARCH_MODE="$1"
            ;;
        --arch=*)
            ARCH_MODE="${1#--arch=}"
            ;;
        -h|--help)
            echo "Usage: $0 [--arch arm64|amd64|both]"
            exit 0
            ;;
        *)
            echo "FAIL: unknown argument: $1" >&2
            exit 2
            ;;
    esac
    shift
done

case "$ARCH_MODE" in
    arm64) ARCHES="arm64" ;;
    amd64) ARCHES="amd64" ;;
    both)  ARCHES="arm64 amd64" ;;
    *) echo "FAIL: invalid --arch '$ARCH_MODE' (expected arm64|amd64|both)" >&2; exit 2 ;;
esac

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd -P)
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
TC="$BUILD/Developer/Platforms/EdenOS.platform/Developer/Toolchains/Default.xctoolchain"
[ -x "$TC/usr/bin/clang" ] || TC="$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain"
CLANG="$TC/usr/bin/clang"
LD64="$TC/usr/bin/ld64"
APPLE_SDK="${SDK:-$(eden_find_sdk)}"
OBJDUMP="$TC/usr/bin/llvm-objdump"
[ -x "$OBJDUMP" ] || OBJDUMP=$(command -v llvm-objdump 2>/dev/null || true)
[ -x "$OBJDUMP" ] || [ -z "$BREW_PREFIX" ] || [ ! -x "$BREW_PREFIX/opt/llvm/bin/llvm-objdump" ] || OBJDUMP="$BREW_PREFIX/opt/llvm/bin/llvm-objdump"
[ -x "$OBJDUMP" ] || OBJDUMP=$(eden_find_tool llvm-objdump 2>/dev/null || command -v objdump 2>/dev/null || true)
CCACHE_BIN=$(command -v ccache 2>/dev/null || true)

SRC_DIR="$ROOT/Frameworks/PDFKit"
export CCACHE_DIR="$BUILD/ccache"
mkdir -p "$CCACHE_DIR"

SRCS="
PDFKitConstants.m
PDFiumBridge.m
PDFAction.m
PDFDestination.m
PDFOutline.m
PDFAnnotation.m
PDFSelection.m
PDFPage.m
PDFDocument.m
PDFView.m
PDFThumbnailView.m
"

build_one_arch() {
    _arch="$1"
    _sys="$BUILD/sysroot-$_arch"
    if [ "$_arch" = "arm64" ]; then
        _ta="arm64"
        _tr="aarch64-apple-darwin"
        _sdk="$( (CDPATH= cd -P -- "$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-arm64.sdk/usr/include" 2>/dev/null && cd ../.. && pwd -P) || echo "$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk")"
        _arch_cflags=""
    else
        _ta="x86_64"
        _tr="x86_64-apple-darwin"
        _sdk="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-amd64.sdk"
        _arch_cflags="-march=penryn -mno-sse4.2 -mno-popcnt -mno-avx -mno-avx2 -mno-fma -mno-f16c -mno-avx512f -mno-bmi2"
        if [ -L "$_sdk" ] || [ ! -d "$_sdk/usr/include" ]; then
            echo "FAIL [$_arch]: amd64 SDK missing or symlinked at $_sdk (refusing to fall back to arm64)" >&2
            exit 1
        fi
    fi

    [ -f "$_sys/usr/lib/libpdfium.dylib" ] || { echo "FAIL [$_arch]: missing $_sys/usr/lib/libpdfium.dylib" >&2; exit 1; }
    [ -f "$_sys/usr/include/pdfium/fpdfview.h" ] || { echo "FAIL [$_arch]: missing $_sys/usr/include/pdfium/fpdfview.h" >&2; exit 1; }

    _obj="$BUILD/out/pdfkit-$_arch"
    _stage="$_obj/PDFKit.framework"
    rm -rf "$_obj"
    mkdir -p "$_obj/objs" \
             "$_obj/inc/PDFKit" \
             "$_stage/Versions/A/Headers" \
             "$_stage/Versions/A/Modules" \
             "$_stage/Versions/A/Resources"

    cp -f "$SRC_DIR/Headers/"*.h "$_obj/inc/PDFKit/"
    cp -f "$SRC_DIR/Headers/"*.h "$_stage/Versions/A/Headers/"
    cp -f "$SRC_DIR/Modules/module.modulemap" "$_stage/Versions/A/Modules/"
    cp -f "$SRC_DIR/Info.plist" "$_stage/Versions/A/Resources/"

    echo "=== [$_arch] Compiling PDFKit.framework ==="
    _objs=""
    for s in $SRCS; do
        _o="$_obj/objs/${s%.m}.o"
        _objs="$_objs $_o"
        unset MACOSX_DEPLOYMENT_TARGET
        if [ -n "$CCACHE_BIN" ]; then
            "$CCACHE_BIN" "$CLANG" \
                -x objective-c -fobjc-arc -fblocks -fPIC -O2 \
                -Wall -Wextra -Wno-unused-parameter -Wno-deprecated-declarations -Wno-nullability-completeness \
                -arch "$_ta" --target="$_tr" $_arch_cflags \
                -isysroot "$APPLE_SDK" -mmacos-version-min=11.0 \
                -I"$_obj/inc" -I"$SRC_DIR" -I"$_sys/usr/include" \
                -c "$SRC_DIR/$s" -o "$_o"
        else
            "$CLANG" \
                -x objective-c -fobjc-arc -fblocks -fPIC -O2 \
                -Wall -Wextra -Wno-unused-parameter -Wno-deprecated-declarations -Wno-nullability-completeness \
                -arch "$_ta" --target="$_tr" $_arch_cflags \
                -isysroot "$APPLE_SDK" -mmacos-version-min=11.0 \
                -I"$_obj/inc" -I"$SRC_DIR" -I"$_sys/usr/include" \
                -c "$SRC_DIR/$s" -o "$_o"
        fi
    done

    echo "=== [$_arch] Linking PDFKit.framework ==="
    unset MACOSX_DEPLOYMENT_TARGET
    "$CLANG" -dynamiclib \
        -arch "$_ta" --target="$_tr" $_arch_cflags \
        --sysroot="$_sdk" -mmacos-version-min=11.0 \
        --ld-path="$LD64" \
        -install_name /System/Library/Frameworks/PDFKit.framework/Versions/A/PDFKit \
        -compatibility_version 1.0.0 -current_version 1.0.0 \
        -L"$_sdk/usr/lib/system" -L"$_sys/usr/lib" \
        -F"$_sys/System/Library/Frameworks" \
        $_objs \
        -lpdfium \
        -framework AppKit -framework CoreGraphics -framework Foundation -framework CoreFoundation \
        -lobjc -lSystem -lm \
        -o "$_stage/Versions/A/PDFKit"

    ln -sfn A "$_stage/Versions/Current"
    ln -sfn Versions/Current/PDFKit "$_stage/PDFKit"
    ln -sfn Versions/Current/Headers "$_stage/Headers"
    ln -sfn Versions/Current/Modules "$_stage/Modules"
    ln -sfn Versions/Current/Resources "$_stage/Resources"

    for _dest_root in "$_sys/System/Library/Frameworks" "$_sdk/System/Library/Frameworks"; do
        mkdir -p "$_dest_root"
        rm -rf "$_dest_root/PDFKit.framework"
        cp -a "$_stage" "$_dest_root/PDFKit.framework"

        # Quartz.framework umbrella compatibility symlink
        mkdir -p "$_dest_root/Quartz.framework/Versions/A/Frameworks"
        ln -sfn A "$_dest_root/Quartz.framework/Versions/Current"
        ln -sfn Versions/Current/Frameworks "$_dest_root/Quartz.framework/Frameworks"
        ln -sfn ../../../../PDFKit.framework "$_dest_root/Quartz.framework/Versions/A/Frameworks/PDFKit.framework"
    done

    echo "=== [$_arch] Binary & AVX hygiene audit ==="
    _bin="$_sys/System/Library/Frameworks/PDFKit.framework/Versions/A/PDFKit"
    _la=$(lipo -archs "$_bin")
    if [ "$_la" != "$_ta" ]; then
        echo "FAIL [$_arch]: lipo -archs = '$_la' (want '$_ta')" >&2
        exit 1
    fi

    _id=$(otool -D "$_bin" | tail -n 1 | tr -d ' \r')
    _want_id="/System/Library/Frameworks/PDFKit.framework/Versions/A/PDFKit"
    if [ "$_id" != "$_want_id" ]; then
        echo "FAIL [$_arch]: otool -D = '$_id' (want '$_want_id')" >&2
        exit 1
    fi

    if otool -L "$_bin" | tail -n +2 | grep -qE '/opt/homebrew|/usr/local|/Users/|@rpath'; then
        echo "FAIL [$_arch]: forbidden host/@rpath leak in otool -L:" >&2
        otool -L "$_bin" >&2
        exit 1
    fi

    if ! otool -L "$_bin" | tail -n +2 | grep -q '/usr/lib/libpdfium.dylib'; then
        echo "FAIL [$_arch]: missing /usr/lib/libpdfium.dylib linkage:" >&2
        otool -L "$_bin" >&2
        exit 1
    fi

    if [ "$_arch" = "amd64" ]; then
        if [ ! -x "$OBJDUMP" ]; then
            echo "FAIL [amd64]: llvm-objdump not found for AVX audit" >&2
            exit 1
        fi
        _avx_hits=$("$OBJDUMP" -d "$_bin" | grep -cE '\t(v[a-z0-9]+|vp[a-z0-9]+|vfmadd|vfmsub|vfnmadd|vfnmsub|vcvtph2ps|vcvtps2ph)\b' || true)
        if [ "$_avx_hits" -ne 0 ]; then
            echo "FAIL [amd64]: found $_avx_hits AVX/AVX2/FMA instructions in $_bin" >&2
            "$OBJDUMP" -d "$_bin" | grep -E '\t(v[a-z0-9]+|vp[a-z0-9]+|vfmadd|vfmsub|vfnmadd|vfnmsub|vcvtph2ps|vcvtps2ph)\b' | head -n 20 >&2
            exit 1
        fi
        echo "  [amd64] AVX/AVX2/FMA audit: 0 instructions (PASS)"
    fi

    echo "  [$_arch] lipo=$_la, install_name=OK, libpdfium=linked, host_leaks=0 (PASS)"
}

for _a in $ARCHES; do
    build_one_arch "$_a"
done

echo "=== build-pdfkit.sh ALL ARCHES ($ARCHES): PASS ==="
