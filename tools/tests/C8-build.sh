#!/bin/sh
set -eu
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
OUT=${1:-$ROOT/out/C8}
CFLAGS="-O2 -std=gnu17 -Wall -Wextra -Wno-unused-parameter -mmacosx-version-min=10.15"
mkdir -p "$OUT"
clang $CFLAGS -o "$OUT/C8-mach" "$HERE/C8-mach.c"
clang $CFLAGS -o "$OUT/C8-vm" "$HERE/C8-vm.c"
"$OUT/C8-mach" > "$HERE/C8-mach.host.txt"
"$OUT/C8-vm" > "$HERE/C8-vm.host.txt"
echo "C8-build: OK"
