#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
. "$ROOT/tools/lib/denim.sh"
SRC=${DENIM_PKG:-$ROOT/tools/clt/xcrun}
OUT=${1:-out/denim-xcrun}
eden_denim_select
DENIM=$EDEN_DENIM_BIN
mkdir -p "$OUT"
ARCH=${DENIM_ARCH:-arm64}
[ "$ARCH" = amd64 ] && ARCH=x86_64
rm -f "$OUT"/xcrun.ext_*.c
if ! "$DENIM" build "$SRC" --emit-c "$OUT/xcrun.c"; then
    rm -rf "$SRC/out"
    exit 1
fi
rm -rf "$SRC/out"
EXTRA_C=
for _c in "$OUT"/xcrun.ext_*.c; do
    [ -f "$_c" ] && EXTRA_C="$EXTRA_C $_c"
done
# shellcheck disable=SC2086
${CC:-clang} -arch "$ARCH" -mmacosx-version-min=11.0 -O2 -std=c11 -Wall -Wextra \
    -fno-strict-aliasing -o "$OUT/xcrun" "$OUT/xcrun.c" $EXTRA_C
echo "$OUT/xcrun"
