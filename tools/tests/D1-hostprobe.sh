#!/bin/sh
# Build and run the host-Mac NSEvent probe (public APIs only).  Writes the
# expected KEYFULL tuples to stdout; D1-keygate.sh saves them for comparison.
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
OUT=${1:-out/D1-hostprobe}
mkdir -p "$OUT"
clang -fobjc-arc -framework AppKit -framework ApplicationServices \
    -framework Carbon -o "$OUT/D1-hostprobe" "$ROOT/tools/tests/D1-hostprobe.m"
"$OUT/D1-hostprobe" > "$OUT/host.log"
grep -a '^EXPECT\|^EXPECTMOD\|^DEAD' "$OUT/host.log"
