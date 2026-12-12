#!/bin/sh
# C11: build the sysctl probe and refresh its host reference output.
set -eu
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
OUT=${1:-$ROOT/out/C11}
CFLAGS="-O2 -std=gnu17 -Wall -Wextra -Wno-unused-parameter -mmacosx-version-min=10.15"
mkdir -p "$OUT"
clang $CFLAGS -o "$OUT/C11-sysctl" "$HERE/C11-sysctl.c"
"$OUT/C11-sysctl" > "$HERE/C11-sysctl.host.txt"
python3 "$HERE/C11-sysctl-classify.py" "$HERE/C11-sysctl.host.txt" \
    "$HERE/C11-sysctl.host.txt"
echo "C11-build: OK"
