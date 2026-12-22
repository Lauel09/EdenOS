#!/bin/sh
# B8 FSEvents differential probe driver.
# Host: compiles tools/tests/B8-fsevents.c against Apple's CoreServices and
# runs it (the committed reference is tools/tests/B8-fsevents.host.txt).
# Guest: set B8_FSEVENTS_BIN to the installed probe binary.
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)

if [ -n "${B8_FSEVENTS_BIN:-}" ]; then
    exec "$B8_FSEVENTS_BIN"
fi

OUT=${B8_OUT:-$ROOT/out/B8}
mkdir -p "$OUT"
xcrun clang -O2 -o "$OUT/B8-fsevents.host" "$ROOT/tools/tests/B8-fsevents.c" \
    -framework CoreServices || exit 1
exec "$OUT/B8-fsevents.host"
