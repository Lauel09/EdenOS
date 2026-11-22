#!/bin/sh
# A1: take a shared QEMU boot slot, run xnu-boot, always release the slot and
# delete the ~350 MB scratch artifacts (keep serial.log/host.log/.ppm).
# Usage: tools/tests/A1-runboot.sh <outname> <xnu-boot args...>
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
RT=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")
COORD=$RT/coord
OUT=$1; shift

free=$(df -g "$ROOT" | awk 'NR==2{print $4}')
min_gb=${A1_MIN_GB:-10}
if [ "${free:-0}" -lt "$min_gb" ]; then
    echo "A1: disk low ($free GB < $min_gb GB); refusing to boot" >&2
    exit 2
fi

slot=""
while :; do
    if mkdir "$COORD/bootslot.1" 2>/dev/null; then slot=1; break; fi
    if mkdir "$COORD/bootslot.2" 2>/dev/null; then slot=2; break; fi
    if mkdir "$COORD/bootslot.3" 2>/dev/null; then slot=3; break; fi
    for n in 1 2 3; do
        d="$COORD/bootslot.$n"
        if [ -d "$d" ] && [ -z "$(ls -A "$d")" ]; then
            age=$(( $(date +%s) - $(stat -f %m "$d") ))
            if [ "$age" -ge 60 ]; then
                echo "A1: reclaiming stale ownerless bootslot.$n (age ${age}s)"
                rmdir "$d" 2>/dev/null || true
            fi
        fi
    done
    echo "A1: all boot slots busy, waiting 5s ($(date +%H:%M:%S))"
    sleep 5
done
echo "A1 $(date +%s)" > "$COORD/bootslot.$slot/owner"
echo "A1: took bootslot.$slot"

cleanup() {
    rm -rf "$ROOT/out/$OUT/root.img" "$ROOT/out/$OUT/vars.fd" \
           "$ROOT/out/$OUT/fat" "$ROOT/out/$OUT/root"
    rm -f "$COORD/bootslot.$slot/owner"
    rmdir "$COORD/bootslot.$slot" 2>/dev/null || true
    echo "A1: released bootslot.$slot"
}
trap cleanup EXIT INT TERM

cd "$ROOT"
BOOT_SCRIPT=${BOOT_SCRIPT:-tools/xnu-boot.sh}
"$BOOT_SCRIPT" --out "out/$OUT" "$@"
