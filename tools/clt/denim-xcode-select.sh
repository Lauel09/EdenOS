#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -eu
SELF_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
PKG=${DENIM_PKG:-$SELF_DIR/xcode-select}
OUT=${1:-out/denim-xcode-select}
DENIM=${DENIM:-$HOME/denim/lang/target/release/denim}
[ -x "$DENIM" ] || DENIM=$HOME/.local/bin/denim
[ -x "$DENIM" ] || DENIM=$(command -v denim 2>/dev/null || true)
[ -x "$DENIM" ] || { echo "missing denim compiler" >&2; exit 1; }
mkdir -p "$OUT"
rm -rf "$OUT/pkg"
cp -R "$PKG" "$OUT/pkg"
rm -rf "$OUT/pkg/out"
"$DENIM" build "$OUT/pkg" --emit-c "$OUT/xcode-select.c"
clang -arch arm64 -mmacosx-version-min=11.0 -O2 -std=c11 -Wall -Wextra \
    -fno-strict-aliasing -o "$OUT/xcode-select" "$OUT/xcode-select.c"
echo "$OUT/xcode-select"
