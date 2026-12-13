#!/bin/sh
set -eu
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../../.." && pwd)
OUT=${1:-$ROOT/out/C17}
mkdir -p "$OUT"
clang -O2 -std=gnu17 -Wall -Wextra -Wno-unused-parameter -mmacosx-version-min=10.15 -o "$OUT/C17-vfs" "$HERE/C17-vfs.c"
rm -rf /tmp/c17vfs
"$OUT/C17-vfs" /tmp > "$HERE/C17-vfs.host.txt"
time "$OUT/C17-vfs" /tmp > /dev/null
shasum -a 256 "$OUT/C17-vfs"
echo "C17-build: OK"
