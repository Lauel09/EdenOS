#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Contributor name: Siddharth Upadhyay
# Contributor email: siddharthu333@gmail.com
# Year: 2026
# HB-METAL-3-mtltrace-gate.sh -- APP-SHARED-METAL-3 slice 15 host trace
# interposer probe plus arm64/amd64 cross-build verification (no VM boot).
set -eu

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
OUT="${GATE_OUT:-$ROOT/../out/HB-METAL-3-mtltrace-gate}"
mkdir -p "$OUT"

echo "=== [host] Building Metal device trace interposer ==="
clang -fobjc-arc -dynamiclib -Wall -Wextra -Wl,-not_for_dyld_shared_cache -framework Foundation -framework Metal \
    "$ROOT/tools/tests/metal/mtltrace.m" -Wl,-install_name,/usr/lib/libmtltrace.dylib \
    -o "$OUT/libmtltrace.dylib"
clang -fobjc-arc -Wall -Wextra -framework Foundation -framework Metal \
    "$ROOT/tools/tests/metal/mtltrace_test.m" -o "$OUT/mtltrace_test"
rm -f "$OUT/trace.log"
MTLTRACE_LOG="$OUT/trace.log" DYLD_INSERT_LIBRARIES="$OUT/libmtltrace.dylib" \
    "$OUT/mtltrace_test" | tee "$OUT/trace-test.log"
grep -q "TRACE_TEST name=Eden Trace Device devices=1 unified=0 queue=nil" "$OUT/trace-test.log"
grep -q "== device created in mtltrace_test" "$OUT/trace.log"
grep -q "MTLDevice name  (returns @" "$OUT/trace.log"
grep -q "MTLDevice hasUnifiedMemory  (returns B)" "$OUT/trace.log"
grep -q "MTLDevice newCommandQueue  (returns @" "$OUT/trace.log"
echo "CHECK host-metal-3-mtltrace: PASS"

if [ "${HOST_ONLY:-0}" = "1" ]; then
    echo "METAL-3-MTLTRACE-GATE-HOST-PASS"
    exit 0
fi

host_sdk=$(xcrun --show-sdk-path)
for arch in arm64 amd64; do
    if [ "$arch" = "arm64" ]; then
        target_arch=arm64
        extra=""
    else
        target_arch=x86_64
        extra="-march=penryn -mno-avx -mno-avx2 -mno-fma"
    fi
    echo "=== [$arch] Cross-building trace interposer dylib ==="
    # shellcheck disable=SC2086
    xcrun clang -arch "$target_arch" -mmacosx-version-min=10.15 -isysroot "$host_sdk" \
        -fobjc-arc -dynamiclib -Wall -Wextra $extra -Wl,-not_for_dyld_shared_cache -framework Foundation -framework Metal \
        "$ROOT/tools/tests/metal/mtltrace.m" -Wl,-install_name,/usr/lib/libmtltrace.dylib \
        -o "$OUT/libmtltrace-$arch.dylib"
    sh "$ROOT/tools/fleet/verify-bin.sh" "$arch" "$OUT/libmtltrace-$arch.dylib"
    echo "CHECK $arch-build-verify: PASS"
done
echo "METAL-3-MTLTRACE-GATE-ALL-PASS"
