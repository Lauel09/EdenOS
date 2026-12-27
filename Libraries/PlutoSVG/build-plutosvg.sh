#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# build-plutosvg.sh -- Dual-arch (arm64 + amd64) pure-C99 builder for
# upstream PlutoVG 1.3.3 (MIT) + PlutoSVG 0.0.8 (MIT) -> libplutosvg.a.
#
# Usage:
#   sh Libraries/PlutoSVG/build-plutosvg.sh [--arch arm64|amd64|both]
set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
ROOT=$(CDPATH= cd -- "$SCRIPT_DIR/../.." && pwd -P)
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)

resolve_sdk() {
    _arch="$1"
    _sdks="$BUILD/Developer/Platforms/EdenOS.platform/Developer/SDKs"
    if [ "$_arch" = "amd64" ]; then
        _cand="$_sdks/EdenOS-amd64.sdk"
        if [ -d "$_cand/usr/include" ]; then
            printf '%s\n' "$_cand"
            return 0
        fi
        echo "error: amd64 SDK missing at $_cand (refusing to fall back to arm64)" >&2
        return 1
    else
        for _cand in "$_sdks/ravynOS-arm64-H10.sdk" "$_sdks/ravynOS-arm64.sdk" "$_sdks/EdenOS-arm64.sdk"; do
            [ -d "$_cand" ] && { printf '%s\n' "$_cand"; return 0; }
        done
    fi
    printf '%s\n' "$_sdks/ravynOS-arm64.sdk"
}

ARCH_MODE="both"
while [ $# -gt 0 ]; do
    case "$1" in
        --arch) ARCH_MODE="$2"; shift 2 ;;
        --arch=*) ARCH_MODE="${1#--arch=}"; shift ;;
        *) echo "usage: $0 [--arch arm64|amd64|both]" >&2; exit 2 ;;
    esac
done

case "$ARCH_MODE" in
    arm64) ARCHES="arm64" ;;
    amd64) ARCHES="amd64" ;;
    both)  ARCHES="arm64 amd64" ;;
    *) echo "error: unknown arch '$ARCH_MODE'" >&2; exit 2 ;;
esac

SRCS="
plutovg/source/plutovg-blend.c
plutovg/source/plutovg-canvas.c
plutovg/source/plutovg-font.c
plutovg/source/plutovg-ft-math.c
plutovg/source/plutovg-ft-raster.c
plutovg/source/plutovg-ft-stroker.c
plutovg/source/plutovg-matrix.c
plutovg/source/plutovg-paint.c
plutovg/source/plutovg-path.c
plutovg/source/plutovg-rasterize.c
plutovg/source/plutovg-surface.c
plutosvg/source/plutosvg.c
"

for arch in $ARCHES; do
    carch="arm64"
    arch_flags=""
    if [ "$arch" = "amd64" ]; then
        carch="x86_64"
        arch_flags="-march=penryn -mno-avx -mno-avx2 -mno-fma"
    fi
    SDK=$(resolve_sdk "$arch")
    sysroot="$BUILD/sysroot-$arch"
    objdir="$BUILD/out/plutosvg-$arch"
    rm -rf "$objdir"
    mkdir -p "$objdir" "$sysroot/usr/lib" "$sysroot/usr/include/plutosvg"

    objs=""
    for src in $SRCS; do
        base=$(basename "$src" .c)
        obj="$objdir/$base.o"
        # shellcheck disable=SC2086
        /usr/bin/clang -arch "$carch" $arch_flags -std=c99 -Os -fPIC \
            -isysroot "$SDK" -mmacosx-version-min=11.0 \
            -DPLUTOVG_BUILD -DPLUTOVG_BUILD_STATIC \
            -DPLUTOSVG_BUILD -DPLUTOSVG_BUILD_STATIC \
            -I"$SCRIPT_DIR/plutovg/include" \
            -I"$SCRIPT_DIR/plutovg/source" \
            -I"$SCRIPT_DIR/plutosvg/source" \
            -Wall -Wextra -Wno-unused-parameter -Wno-sign-compare \
            -Wno-missing-field-initializers -Wno-unused-function -Wno-incompatible-sysroot \
            -c "$SCRIPT_DIR/$src" -o "$obj"
        objs="$objs $obj"
    done

    out_a="$sysroot/usr/lib/libplutosvg.a"
    rm -f "$out_a"
    /usr/bin/ar rcs "$out_a" $objs
    /usr/bin/ranlib "$out_a" >/dev/null 2>&1 || true

    cp -f "$SCRIPT_DIR/plutovg/include/plutovg.h" "$sysroot/usr/include/plutosvg/"
    cp -f "$SCRIPT_DIR/plutosvg/source/plutosvg.h" "$sysroot/usr/include/plutosvg/"

    got_arch=$(lipo -archs "$out_a")
    [ "$got_arch" = "$carch" ] || {
        echo "FAIL: $out_a arch=$got_arch want=$carch" >&2
        exit 1
    }
    sz=$(wc -c < "$out_a" | tr -d ' ')
    echo "PlutoSVG [$arch]: built & staged $out_a ($sz bytes, arch=$got_arch)"
done
