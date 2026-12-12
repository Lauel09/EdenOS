#!/bin/sh
set -eu
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
OUT=${OUT:-$ROOT/out/C5}
mkdir -p "$OUT/bin"
for p in signals pthread kqueue process pipe-pty mmap limits; do
	clang -O2 -std=gnu17 -Wall -Wextra -Wno-unused-parameter \
		-o "$OUT/bin/C5-$p" "$HERE/C5-$p.c"
done
echo "C5-build-probes: OK"
