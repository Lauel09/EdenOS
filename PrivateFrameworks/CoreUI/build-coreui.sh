#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# build-coreui.sh -- Build & stage CoreUI.framework for arm64 and/or amd64.
set -eu

ARCH_MODE="${1:-both}"
case "$ARCH_MODE" in
    --arch) ARCH_MODE="${2:-both}" ;;
    --arch=*) ARCH_MODE="${ARCH_MODE#--arch=}" ;;
esac

case "$ARCH_MODE" in
    arm64) ARCHES="arm64" ;;
    amd64) ARCHES="amd64" ;;
    both)  ARCHES="arm64 amd64" ;;
    *) echo "usage: $0 [--arch arm64|amd64|both]" >&2; exit 2 ;;
esac

HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd -P)
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)

resolve_sdk() {
    _arch="$1"
    for _plat in EdenOS.platform ravynOS.platform; do
        _sdks="$BUILD/Developer/Platforms/$_plat/Developer/SDKs"
        if [ "$_arch" = "amd64" ]; then
            _cand="$_sdks/EdenOS-amd64.sdk"
            if [ -d "$_cand/usr/include" ]; then
                printf '%s\n' "$_cand"
                return 0
            fi
        else
            for _cand in "$_sdks/ravynOS-arm64-H10.sdk" "$_sdks/ravynOS-arm64.sdk" "$_sdks/EdenOS-arm64.sdk"; do
                [ -d "$_cand" ] && { printf '%s\n' "$_cand"; return 0; }
            done
        fi
    done
    if [ "$_arch" = "amd64" ]; then
        echo "error: amd64 SDK missing at $BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/EdenOS-amd64.sdk (refusing to fall back to arm64)" >&2
        return 1
    fi
    printf '%s\n' "$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
}

C_SRCS="bom.c lzfse.c deepmap2.c car.c HarmonyTheme.c"
M_SRCS="CoreUI.m CoreUISymbols.m"
HEADERS="CoreUI.h CoreUISymbols.h HarmonyTheme.h car.h bom.h deepmap2.h lzfse.h"

for a in $ARCHES; do
    CLANG_ARCH="arm64"
    TARGET="arm64-apple-macos15.0"
    ARCH_FLAGS=""
    if [ "$a" = "amd64" ]; then
        CLANG_ARCH="x86_64"
        TARGET="x86_64-apple-macos15.0"
        ARCH_FLAGS="-march=penryn -mno-avx -mno-avx2 -mno-fma"
    fi
    SDK=$(resolve_sdk "$a")

    SYSROOT="$BUILD/sysroot-$a"
    PLUTOLIB="$SYSROOT/usr/lib/libplutosvg.a"
    if [ ! -f "$PLUTOLIB" ]; then
        sh "$ROOT/Libraries/PlutoSVG/build-plutosvg.sh" --arch "$a"
    fi
    LZFSELIB="$SYSROOT/usr/lib/liblzfse.a"
    if [ ! -f "$LZFSELIB" ]; then
        make -C "$ROOT/contrib/lzfse" TARGET_ARCH="$a" install
    fi

    OBJDIR="/tmp/eden-coreui-obj-$a"
    rm -rf "$OBJDIR"
    mkdir -p "$OBJDIR"

    /usr/bin/python3 "$ROOT/tools/build-harmony-theme.py" --fallback-only \
        --emit-fallback-header "$OBJDIR/HarmonyThemeFallback.h"

    COMMON_FLAGS="-target $TARGET -arch $CLANG_ARCH $ARCH_FLAGS -isysroot $SDK \
        -Os -fPIC -Wall -Wextra -Wno-unused-parameter -Wno-incompatible-sysroot -Wno-missing-method-return-type \
        -I$HERE \
        -I$OBJDIR \
        -I$ROOT/Libraries/zlib \
        -isystem $ROOT/contrib/lzfse/src \
        -I$ROOT/Libraries/PlutoSVG/plutovg/include \
        -I$ROOT/Libraries/PlutoSVG/plutosvg/source \
        -F$SYSROOT/System/Library/Frameworks \
        -F$SYSROOT/System/Library/PrivateFrameworks"

    OBJS=""
    for src in $C_SRCS; do
        obj="$OBJDIR/${src}.o"
        /usr/bin/clang $COMMON_FLAGS -std=c11 -c "$HERE/$src" -o "$obj"
        OBJS="$OBJS $obj"
    done
    for src in $M_SRCS; do
        obj="$OBJDIR/${src}.o"
        /usr/bin/clang $COMMON_FLAGS -fobjc-arc -fblocks -c "$HERE/$src" -o "$obj"
        OBJS="$OBJS $obj"
    done

    FW="$OBJDIR/CoreUI.framework"
    mkdir -p "$FW/Versions/A/Headers" "$FW/Versions/A/Resources"
    /usr/bin/clang -arch "$CLANG_ARCH" \
        -dynamiclib \
        -install_name "/System/Library/PrivateFrameworks/CoreUI.framework/Versions/A/CoreUI" \
        -Wl,-current_version,809.0 -Wl,-compatibility_version,1.0 \
        -Wl,-syslibroot,"$SYSROOT" \
        -F"$SYSROOT/System/Library/Frameworks" \
        -L"$SYSROOT/usr/lib" -L"$SYSROOT/usr/lib/system" \
        $OBJS "$PLUTOLIB" -Wl,-load_hidden,"$LZFSELIB" \
        -framework Foundation -framework CoreFoundation -framework CoreGraphics \
        -lobjc -lz -lm -lSystem \
        -o "$FW/Versions/A/CoreUI"

    for h in $HEADERS; do
        cp "$HERE/$h" "$FW/Versions/A/Headers/$h"
    done
    cp "$HERE/Info.plist" "$FW/Versions/A/Resources/Info.plist"
    ln -sfn A "$FW/Versions/Current"
    ln -sfn Versions/Current/CoreUI "$FW/CoreUI"
    ln -sfn Versions/Current/Headers "$FW/Headers"
    ln -sfn Versions/Current/Resources "$FW/Resources"

    # Binary hygiene checks
    GOT_ARCH=$(lipo -archs "$FW/Versions/A/CoreUI")
    if [ "$GOT_ARCH" != "$CLANG_ARCH" ]; then
        echo "FAIL: CoreUI [$a] lipo=$GOT_ARCH want=$CLANG_ARCH" >&2
        exit 1
    fi
    GOT_ID=$(otool -D "$FW/Versions/A/CoreUI" | tail -n 1)
    if [ "$GOT_ID" != "/System/Library/PrivateFrameworks/CoreUI.framework/Versions/A/CoreUI" ]; then
        echo "FAIL: CoreUI [$a] install_name=$GOT_ID" >&2
        exit 1
    fi
    if otool -L "$FW/Versions/A/CoreUI" | grep -qE '/opt/homebrew|/usr/local'; then
        echo "FAIL: CoreUI [$a] has forbidden host library reference" >&2
        otool -L "$FW/Versions/A/CoreUI" >&2
        exit 1
    fi

    # Stage into sysroot (and SDK headers)
    DEST="$SYSROOT/System/Library/PrivateFrameworks/CoreUI.framework"
    mkdir -p "$SYSROOT/System/Library/PrivateFrameworks"
    rm -rf "$DEST"
    cp -Rf "$FW" "$DEST"

    if [ -d "$SDK/System/Library/PrivateFrameworks" ]; then
        mkdir -p "$SDK/System/Library/PrivateFrameworks/CoreUI.framework/Versions/A/Headers"
        for h in $HEADERS; do
            cp "$HERE/$h" "$SDK/System/Library/PrivateFrameworks/CoreUI.framework/Versions/A/Headers/$h"
        done
    fi

    SZ=$(wc -c < "$DEST/Versions/A/CoreUI" | tr -d ' ')
    echo "CoreUI [$a]: built & staged ($GOT_ARCH, $SZ bytes) -> $DEST"
done
