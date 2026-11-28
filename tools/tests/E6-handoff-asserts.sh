#!/bin/sh
# E6-handoff-asserts gate (lane step 2):
#   1. host probe against Apple's boot.h == committed expected file, and the
#      generated loader assert header carries every fact;
#   2. loader builds with those asserts (clang + lld-link, PE32+ check);
#   3. kernel builds with bmake -f tools/kbuild-safe.mk kseq;
#   4. regression floor PASS (drawshot, wsdrawshot, multi-user login).
# Prints PASS or a specific, observed reason; exit 0/1.
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
cd "$ROOT" || exit 1
OUT=out/E6-asserts
mkdir -p "$OUT"

sh tools/tests/E6-layout.sh || { echo "E6-handoff-asserts FAIL: layout probe"; exit 1; }

if ./tools/bootloader/build.sh -o "$OUT/BOOTX64.EFI" > "$OUT/loader-build.log" 2>&1; then
    echo "E6-handoff-asserts: loader built ($(wc -c < "$OUT/BOOTX64.EFI" | tr -d ' ') bytes)"
else
    echo "E6-handoff-asserts FAIL: loader build (see $OUT/loader-build.log)"
    exit 1
fi
rm -f tools/bootloader/*.o

if bmake -f tools/kbuild-safe.mk kseq > "$OUT/kernel-build.log" 2>&1; then
    echo "E6-handoff-asserts: kernel built ($(tail -1 "$OUT/kernel-build.log" | cut -c1-120))"
else
    echo "E6-handoff-asserts FAIL: kernel build (see $OUT/kernel-build.log, last 20 lines below)"
    tail -20 "$OUT/kernel-build.log"
    exit 1
fi

if sh tools/tests/Y4-regfloor.sh > "$OUT/floor.log" 2>&1; then
    echo "E6-handoff-asserts: regression floor PASS (out/Y4-{drawshot,wsdrawshot,mulogin})"
else
    echo "E6-handoff-asserts FAIL: regression floor (see $OUT/floor.log)"
    tail -30 "$OUT/floor.log"
    exit 1
fi
echo "E6-handoff-asserts PASS"
exit 0
