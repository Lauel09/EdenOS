#!/bin/sh
# A4 backlog item 4: bounded QEMU tuning measurement under ONE shared bootslot.
#
# Usage: tools/tests/A4-tune.sh REPS 'name::extra qemu args' ...
# Each config is booted REPS times with a short single-user script that stops
# at DRAW-EXIT (proves firmware + kernel + userspace were reached).  Prints a
# table of QEMU-ran seconds and whether the guest marker was seen.  Images are
# freed after every leg; the bootslot is always released.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
cd "$ROOT" || exit 2
RT=$(sh tools/find-rt.sh "$ROOT")
COORD=$RT/coord
REPS=${1:-1}; shift
case $REPS in ''|*[!0-9]*|0) echo "A4-tune: REPS must be a positive integer" >&2; exit 2 ;; esac
[ $# -gt 0 ] || { echo "A4-tune: no configs given" >&2; exit 2; }

SLOT=""
cleanup() {
    for d in "$ROOT"/out/A4-tune-*; do
        [ -d "$d" ] || continue
        rm -rf "$d/root.img" "$d/vars.fd" "$d/fat" "$d/root"
    done
    if [ -n "$SLOT" ]; then
        rm -f "$COORD/$SLOT/owner"
        rmdir "$COORD/$SLOT" 2>/dev/null || true
    fi
}
trap cleanup EXIT HUP INT TERM

SLOT=$(Z8_BOOTSLOT_TIMEOUT=${Z8_BOOTSLOT_TIMEOUT:-1800} \
       sh tools/tests/Z8-bootslot.sh "$COORD" "A4 tune $(date +%s)") || {
    echo "A4-tune: could not take a bootslot" >&2; exit 2; }
echo "A4-tune: took $SLOT at $(date +%s)"

printf '%-16s %3s %8s  %s\n' config rep qemu_s marker
for spec in "$@"; do
    name=${spec%%::*}
    extra=${spec#*::}
    r=1
    while [ "$r" -le "$REPS" ]; do
        out=out/A4-tune-$name-$r
        A4_QEMU_EXTRA="$extra" XNU_BOOT_FAST=1 \
            sh tools/xnu-boot.sh --boot-args -s \
                --serial-input tools/tests/drawshot-serial.txt \
                --stop-on '^DRAW-EXIT' --secs 240 --out "$out" \
                > "$out.run.log" 2>&1
        ran=$(sed -n 's/.*QEMU ran \([0-9]*\)s.*/\1/p' "$out/host.log" 2>/dev/null | tail -1)
        marker=MISS
        grep -a -q '^DRAW-EXIT=0' "$out/serial.log" 2>/dev/null && marker=OK
        [ -n "$ran" ] || ran=0
        printf '%-16s %3s %8s  %s\n' "$name" "$r" "$ran" "$marker"
        rm -rf "$out/root.img" "$out/vars.fd" "$out/fat" "$out/root"
        r=$((r + 1))
    done
done
