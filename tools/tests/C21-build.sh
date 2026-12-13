#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
OUT=$ROOT/out/C21/bin
mkdir -p "$OUT"
clang -arch arm64 -O2 -o "$OUT/C21stress" "$ROOT/tools/tests/C21-execstress.c"
clang++ -arch arm64 -O2 -o "$OUT/C21cxx" "$ROOT/tools/tests/C21-cxx.cpp"
clang -arch arm64 -O2 -o "$OUT/C21dl" "$ROOT/tools/tests/C21-dl.c"
clang -arch arm64 -O2 -o "$OUT/C21pagein" "$ROOT/tools/tests/C21-pagein.c"
if [ -f "$ROOT/out/B5/bin/otool" ]; then
	cp "$ROOT/out/B5/bin/otool" "$OUT/otool"
else
	cp /Library/Developer/CommandLineTools/usr/bin/otool-classic "$OUT/otool"
fi
