#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
SELF_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
. "$SELF_DIR/../lib/denim.sh"
PKG=${DENIM_PKG:-$SELF_DIR/xcode-select}
OUT=${1:-out/denim-xcode-select}
eden_denim_select
DENIM=$EDEN_DENIM_BIN
mkdir -p "$OUT"
ARCH=${DENIM_ARCH:-arm64}
[ "$ARCH" = amd64 ] && ARCH=x86_64
rm -f "$OUT"/xcode-select.ext_*.c
if ! "$DENIM" build "$PKG" --emit-c "$OUT/xcode-select.c"; then
    rm -rf "$PKG/out"
    exit 1
fi
rm -rf "$PKG/out"
EXTRA_C=
for _c in "$OUT"/xcode-select.ext_*.c; do
    [ -f "$_c" ] && EXTRA_C="$EXTRA_C $_c"
done
# shellcheck disable=SC2086
${CC:-clang} -arch "$ARCH" -mmacosx-version-min=11.0 -O2 -std=c11 -Wall -Wextra \
    -fno-strict-aliasing -o "$OUT/xcode-select" "$OUT/xcode-select.c" $EXTRA_C
echo "$OUT/xcode-select"
