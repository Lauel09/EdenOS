#!/bin/sh
# D6: take a shared QEMU boot slot, run xnu-boot in the FOREGROUND, always
# release the slot and delete the ~350 MB scratch artifacts.
# Usage: tools/tests/D6-runboot.sh <outname> <xnu-boot args...>
set -u
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
RT=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")
COORD=$RT/coord
OUT=$1; shift

free=$(df -g "$ROOT" | awk 'NR==2{print $4}')
if [ "${free:-0}" -lt 20 ]; then
    rm -rf "$ROOT"/out/D6-*/root.img "$ROOT"/out/D6-*/vars.fd \
           "$ROOT"/out/D6-*/fat "$ROOT"/out/D6-*/root
fi
min_gb=${D6_MIN_GB:-10}
while [ "${free:-0}" -lt "$min_gb" ]; do
    echo "D6: disk low (${free} GB < ${min_gb} GB); waiting 300 s" >&2
    sleep 300
    free=$(df -g "$ROOT" | awk 'NR==2{print $4}')
done

slot=""
while :; do
    for n in 1 2 3; do
        if mkdir "$COORD/bootslot.$n" 2>/dev/null; then slot=$n; break; fi
    done
    [ -n "$slot" ] && break
    echo "D6: all boot slots busy, waiting 20 s ($(date +%H:%M:%S))" >&2
    sleep 20
done
printf 'D6 %s %s\n' "$$" "$(date +%s)" > "$COORD/bootslot.$slot/owner"
echo "D6: took bootslot.$slot"

cleanup() {
    rm -rf "$ROOT/out/$OUT/root.img" "$ROOT/out/$OUT/vars.fd" \
           "$ROOT/out/$OUT/fat" "$ROOT/out/$OUT/root"
    rm -f "$COORD/bootslot.$slot/owner"
    rmdir "$COORD/bootslot.$slot" 2>/dev/null || true
    echo "D6: released bootslot.$slot"
}
trap cleanup EXIT INT TERM

cd "$ROOT"
BOOT_SCRIPT=${BOOT_SCRIPT:-tools/xnu-boot.sh}
"$BOOT_SCRIPT" --out "out/$OUT" "$@"
