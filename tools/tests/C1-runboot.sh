#!/bin/sh
# C1: take a shared QEMU bootslot, run xnu-boot in the FOREGROUND, always
# release the slot and delete the ~350 MB scratch artifacts.  Disk rules from
# COMMON.md section 2: clean own outputs under 20 GB, wait under 10 GB.
# Usage: tools/tests/C1-runboot.sh <outname> <xnu-boot args...>
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
RT=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")
COORD=$RT/coord
OUT=$1; shift

free=$(df -g "$ROOT" | awk 'NR==2{print $4}')
if [ "${free:-0}" -lt 20 ]; then
    rm -rf "$ROOT"/out/C1-*/root.img "$ROOT"/out/C1-*/vars.fd \
           "$ROOT"/out/C1-*/fat "$ROOT"/out/C1-*/root
fi
# Default follows COMMON.md's 10 GB floor.  C1_MIN_GB is an emergency
# override for the short sprint (after a 300 s wait has already elapsed and
# ten workers keep the shared disk below the floor); a boot needs ~1.4 GB.
min_gb=${C1_MIN_GB:-10}
while [ "${free:-0}" -lt "$min_gb" ]; do
    echo "C1: disk low (${free} GB < ${min_gb} GB); waiting 300 s" >&2
    sleep 300
    free=$(df -g "$ROOT" | awk 'NR==2{print $4}')
done

slot=""
while :; do
    for n in 1 2 3; do
        if mkdir "$COORD/bootslot.$n" 2>/dev/null; then slot=$n; break; fi
    done
    [ -n "$slot" ] && break
    echo "C1: all boot slots busy, waiting 20 s ($(date +%H:%M:%S))" >&2
    sleep 20
done
printf 'C1 %s %s\n' "$$" "$(date +%s)" > "$COORD/bootslot.$slot/owner"
echo "C1: took bootslot.$slot"

cleanup() {
    rm -rf "$ROOT/out/$OUT/root.img" "$ROOT/out/$OUT/vars.fd" \
           "$ROOT/out/$OUT/fat" "$ROOT/out/$OUT/root" \
           "$ROOT/out/.A4-image-cache"
    rm -f "$COORD/bootslot.$slot/owner"
    rmdir "$COORD/bootslot.$slot" 2>/dev/null || true
    echo "C1: released bootslot.$slot"
}
trap cleanup EXIT INT TERM

cd "$ROOT"
BOOT_SCRIPT=${BOOT_SCRIPT:-tools/xnu-boot.sh}
"$BOOT_SCRIPT" --out "out/$OUT" "$@"
