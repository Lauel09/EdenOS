#!/bin/bash
# X4 boot-time measurement: 3 multi-user boots, record firmware->login:
# from the QEMU-START / SERIAL-EXPECT-MATCHED epochs in each host.log.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
COORD=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")/coord
cd "$ROOT" || exit 2
export XNU_BOOT_FAST=1
for n in 1 2 3; do
    SLOT=""
    cleanup() { [ -z "$SLOT" ] || { rm -f "$COORD/$SLOT/owner"; rmdir "$COORD/$SLOT" 2>/dev/null || true; }; }
    trap cleanup EXIT HUP INT TERM
    until mkdir "$COORD/bootslot.1" 2>/dev/null || mkdir "$COORD/bootslot.2" 2>/dev/null; do sleep 20; done
    if [ -f "$COORD/bootslot.1/owner" ] 2>/dev/null; then SLOT=bootslot.2; else SLOT=bootslot.1; fi
    echo "X4 $(date +%s)" > "$COORD/$SLOT/owner"
    OUT="out/X4-boottime$n"
    tools/xnu-boot.sh --fast --serial-expect 'login: ' \
        --serial-input "$HERE/X4-bootserial.txt" \
        --stop-on '^X4-BOOT-MEASURED' --secs 240 --out "$OUT" > "$OUT-run.log" 2>&1
    rc=$?
    cleanup; SLOT=""
    start=$(grep -aho 'QEMU-START epoch=[0-9]*' "$OUT/host.log" "$OUT-run.log" | tail -1 | cut -d= -f2)
    login=$(grep -aho 'SERIAL-EXPECT-MATCHED epoch=[0-9]*' "$OUT/host.log" "$OUT-run.log" | tail -1 | cut -d= -f2)
    if [ -n "$start" ] && [ -n "$login" ]; then
        echo "boot$n: firmware->login=$((login-start))s (start=$start login=$login) rc=$rc"
    else
        echo "boot$n: MISSING timestamps rc=$rc"
    fi
done
