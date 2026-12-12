#!/bin/sh
# C12: build the file-system/process-info parity probe and refresh its host
# reference output.
set -eu
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
OUT=${1:-$ROOT/out/C12}
CFLAGS="-O2 -std=gnu17 -Wall -Wextra -Wno-unused-parameter -mmacosx-version-min=10.15"
mkdir -p "$OUT/bin"
clang $CFLAGS -o "$OUT/bin/C12-parity" "$HERE/C12-parity.c"
"$OUT/bin/C12-parity" > "$HERE/C12-parity.host.txt"
echo "C12-build: OK"
