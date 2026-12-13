#!/bin/sh
# C14: build the libdispatch/libxpc parity probe and refresh its host reference.
set -eu
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
OUT=${1:-$ROOT/out/C14}
CFLAGS="-O2 -std=gnu17 -Wall -Wextra -Wno-unused-parameter -mmacosx-version-min=10.15"
mkdir -p "$OUT/bin"
clang $CFLAGS -o "$OUT/bin/C14-xpc-dispatch" "$HERE/C14-xpc-dispatch.c"
"$OUT/bin/C14-xpc-dispatch" > "$HERE/C14-xpc-dispatch.host.txt"
echo "C14-build: OK"
