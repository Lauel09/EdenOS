#!/bin/sh
set -eu
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
OUT=${1:-$ROOT/out/C15}
mkdir -p "$OUT/bin" "$OUT/lib"
CXXFLAGS="-O2 -std=c++23 -Wall -Wextra -Wno-deprecated-declarations -mmacosx-version-min=26.0 -arch arm64"
clang++ $CXXFLAGS -dynamiclib -o "$OUT/lib/libC15helper.dylib" "$HERE/C15-helper.cpp" -Wl,-install_name,@rpath/libC15helper.dylib
clang++ $CXXFLAGS -o "$OUT/bin/C15-libcxx" "$HERE/C15-libcxx.cpp" -L"$OUT/lib" -Wl,-rpath,@loader_path/../lib -lC15helper
"$OUT/bin/C15-libcxx" > "$HERE/C15-libcxx.host.txt"
python3 "$HERE/C15-audit.py" > "$OUT/audit-run.txt"
cat "$OUT/audit-run.txt"
echo "C15-build: OK"
