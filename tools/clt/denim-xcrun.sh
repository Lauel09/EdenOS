#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
SRC=${DENIM_PKG:-$ROOT/tools/clt/xcrun}
OUT=${1:-out/denim-xcrun}
DENIM=${DENIM:-$HOME/denim/lang/target/release/denim}
[ -x "$DENIM" ] || DENIM=$HOME/.local/bin/denim
[ -x "$DENIM" ] || DENIM=$(command -v denim 2>/dev/null || true)
[ -x "$DENIM" ] || { echo "missing denim compiler" >&2; exit 1; }
mkdir -p "$OUT"
ARCH=${DENIM_ARCH:-arm64}
[ "$ARCH" = amd64 ] && ARCH=x86_64
"$DENIM" build "$SRC" --emit-c "$OUT/xcrun.c"
${CC:-clang} -arch "$ARCH" -mmacosx-version-min=11.0 -O2 -std=c11 -Wall -Wextra \
    -fno-strict-aliasing -o "$OUT/xcrun" "$OUT/xcrun.c"
echo "$OUT/xcrun"
