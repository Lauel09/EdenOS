#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../../.." && pwd -P)
OUT=$ROOT/out/F5
mkdir -p "$OUT"
xcrun clang -x objective-c "$ROOT/tools/tests/objc-initialize/objcinitprobe.m" -o "$OUT/objcinitprobe.host" \
    -framework Foundation -framework CoreFoundation -Wall 2>"$OUT/objcinitprobe.host.build.log"
"$OUT/objcinitprobe.host" > "$OUT/objcinitprobe.host.txt" 2>&1
cat "$OUT/objcinitprobe.host.txt"
