#!/bin/sh
set -eu
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
OUT=$ROOT/out/C25/stage
mkdir -p "$OUT" "$ROOT/out/C25/host"
clang -O2 -std=gnu17 -Wall -mmacosx-version-min=10.15 -o "$OUT/C25probe" "$HERE/C25-probe.c"
clang -O2 -std=gnu17 -Wall -mmacosx-version-min=10.15 -o "$ROOT/out/C25/host/C25probe" "$HERE/C25-probe.c"
sh "$HERE/C25-run.sh" host > "$ROOT/out/C25/probe.host.txt" 2>&1
sh "$HERE/C25-run.sh" host > "$ROOT/out/C25/probe.host2.txt" 2>&1
diff "$ROOT/out/C25/probe.host.txt" "$ROOT/out/C25/probe.host2.txt"
diff "$HERE/C25-probe.host.txt" "$ROOT/out/C25/probe.host.txt"
echo "C25-build: OK sha=$(shasum -a 256 "$OUT/C25probe" | cut -d' ' -f1)"
