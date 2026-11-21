#!/bin/sh
# Z9-tools.sh -- one-command reproduction of the Z9 item-4 gate from ANY
# tree (main or worktree). Builds the two host-built CLI tools with Apple's
# SDK, stages them, runs one foreground boot under a shared bootslot, then
# scores host vs guest. The merger can run this directly after step 3.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
cd "$ROOT" || exit 1

echo "Z9-tools: building host binaries"
sh "$HERE/Z9-build-tools.sh" || { echo "Z9-tools: build FAILED"; exit 1; }
sh "$HERE/Y9-stage.sh" || { echo "Z9-tools: stage FAILED"; exit 1; }

n=1
while [ -d "out/Z9-tools-$n" ] || [ -f "out/Z9-tools-$n-run.log" ]; do n=$((n+1)); done
OUT="out/Z9-tools-$n"

echo "Z9-tools: boot -> $OUT"
XNU_BOOT_FAST=1 sh "$HERE/Y9-boot.sh" tools \
    tools/xnu-boot.sh --boot-args -s \
    --serial-input "$HERE/Z9-tools-serial.txt" \
    --stop-on 'Z9TOOLS-ALL-DONE-60' --secs 600 --out "$OUT" \
    > "$OUT-run.log" 2>&1 || true
sh "$HERE/Z9-tools-gate.sh" "$OUT"
rc=$?
rm -rf "$OUT/root.img" "$OUT/vars.fd" "$OUT/fat" "$OUT/root"
echo "Z9-tools: rc=$rc out=$OUT"
exit $rc
