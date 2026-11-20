#!/bin/sh
# w3-realboot.sh -- run `bootcheck --profile real` under a shared bootslot.
#
# Wrapper around tools/bootcheck.sh for the W3 real-image gates.  Takes a
# bootslot with COMMON.md section 2's loop, writes our owner file, always
# releases the slot (including on failure/timeout), and cleans bulky boot
# artifacts afterwards while keeping logs/screenshots as evidence.
#
# Usage: w3-realboot.sh <out-name> <image> [extra bootcheck args...]
#   e.g. w3-realboot.sh real-1 out/W3-real/ravynos.img --timeout 240
# The image may be relative to the repo root; bootcheck --profile real finds
# the <base>.esp.img / <base>.hfs.img sidecars next to it.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
COORD=$(CDPATH= cd -- "$ROOT/../../.." && pwd)/coord
NAME=$1; shift
IMAGE=$1; shift
case $IMAGE in /*) ;; *) IMAGE="$ROOT/$IMAGE" ;; esac
OUT="$ROOT/out/W3-$NAME"
mkdir -p "$OUT"

# Disk rules (COMMON.md section 2): free up our own bulky artifacts below
# 20 GB, and refuse to boot under 10 GB.
free=$(df -g "$ROOT" | awk 'NR==2{print $4}')
if [ "${free:-0}" -lt 20 ]; then
    rm -f "$ROOT"/out/W3-*/root.img "$ROOT"/out/W3-*/vars.fd \
          "$ROOT"/out/W3-*/OVMF_VARS.fd 2>/dev/null || true
fi
free=$(df -g "$ROOT" | awk 'NR==2{print $4}')
while [ "${free:-0}" -lt 10 ]; do
    printf 'w3-realboot: disk under 10 GB, waiting 300s\n' >&2
    sleep 300
    free=$(df -g "$ROOT" | awk 'NR==2{print $4}')
done

SLOT=
release() {
    # rmdir only removes empty dirs: delete our owner file first, otherwise a
    # failed boot leaks its slot and blocks later workers (COMMON section 2).
    if [ -n "$SLOT" ]; then
        rm -f "$COORD/$SLOT/owner" 2>/dev/null || true
        rmdir "$COORD/$SLOT" 2>/dev/null || true
    fi
}
trap release EXIT HUP INT TERM

# COMMON.md section 2: at most two boots, take a slot before booting.
while :; do
    if mkdir "$COORD/bootslot.1" 2>/dev/null; then SLOT=bootslot.1; break; fi
    if mkdir "$COORD/bootslot.2" 2>/dev/null; then SLOT=bootslot.2; break; fi
    sleep 20
done
printf 'W3 %s %s\n' "$$" "$(date +%s)" > "$COORD/$SLOT/owner"
printf 'w3-realboot: took %s, outdir %s\n' "$SLOT" "$OUT"

FW=/opt/homebrew/share/qemu/edk2-x86_64-code.fd
VARS=/opt/homebrew/share/qemu/edk2-i386-vars.fd
OVMF_CODE="$FW" OVMF_VARS="$VARS" \
    sh "$ROOT/tools/bootcheck.sh" --profile real --uefi --outdir "$OUT" \
        --json "$OUT/verdict.json" "$IMAGE" "$@"
rc=$?

# Keep logs and any .ppm the gate cites; drop bulky runtime artifacts.
rm -f "$OUT/vars.fd" "$OUT/OVMF_VARS.fd" "$OUT/root.img" 2>/dev/null || true
printf 'w3-realboot: bootcheck exit=%s, releasing %s\n' "$rc" "$SLOT"
exit "$rc"
