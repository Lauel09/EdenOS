#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
# Survey: CF-only probes, host golden x2 vs Eden CoreFoundation via DYLD_FRAMEWORK_PATH.
set -u
BASE=/Users/ariya/eden-os
SRC=$(cd "$(dirname "$0")" && pwd)
OUT=${OUT:-$BASE/out/F115/results}
SYS=$BASE/build/sysroot-arm64
mkdir -p "$OUT/bins"
for m in "$SRC"/*.m; do
    p=$(basename "$m" .m)
    if ! clang -arch arm64 -mmacos-version-min=11.0 -fblocks -framework CoreFoundation -o "$OUT/bins/$p" "$m" 2> "$OUT/$p.build.err"; then
        echo "BUILDFAIL $p"; head -5 "$OUT/$p.build.err"; continue
    fi
    timeout 5 "$OUT/bins/$p" > "$OUT/$p.host1.txt" 2> "$OUT/$p.host1.err"; r1=$?
    timeout 5 "$OUT/bins/$p" > "$OUT/$p.host2.txt" 2> "$OUT/$p.host2.err"; r2=$?
    if [ $r1 -ne 0 ] || [ $r2 -ne 0 ]; then echo "HOSTRUNFAIL $p ($r1/$r2)"; continue; fi
    if ! diff -q "$OUT/$p.host1.txt" "$OUT/$p.host2.txt" >/dev/null; then echo "HOSTNONDET $p"; diff "$OUT/$p.host1.txt" "$OUT/$p.host2.txt" | head -6; continue; fi
    timeout 5 env DYLD_FRAMEWORK_PATH="$SYS/System/Library/Frameworks" "$OUT/bins/$p" > "$OUT/$p.eden.txt" 2> "$OUT/$p.eden.err"; re=$?
    if [ $re -ne 0 ]; then
        echo "EDENFAIL($re) $p"
        tail -2 "$OUT/$p.eden.err"
        continue
    fi
    if diff -q "$OUT/$p.host1.txt" "$OUT/$p.eden.txt" >/dev/null; then
        echo "PASS $p"
    else
        echo "DIFF $p $(diff "$OUT/$p.host1.txt" "$OUT/$p.eden.txt" | grep -c '^[<>]') lines"
    fi
done
