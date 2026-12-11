#!/bin/sh
# Z5 boot runner: take a shared QEMU bootslot, run xnu-boot.sh in the
# FOREGROUND, always release the slot and clean this boot's heavy artifacts.
# Usage: sh tools/tests/Z5-boot.sh <out-dir> [xnu-boot options...]
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
COORD=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")/coord
OUT=$1; shift
cd "$ROOT" || exit 2

# Disk guard (COMMON section 2).
free=$(df -g "$ROOT" | awk 'NR==2{print $4}')
if [ "${free:-0}" -lt 20 ]; then
    rm -f "$ROOT"/out/Z5-*/root.img "$ROOT"/out/Z5-*/vars.fd \
          "$ROOT"/out/Z5-*/fat "$ROOT"/out/Z5-*/root 2>/dev/null || true
fi
free=$(df -g "$ROOT" | awk 'NR==2{print $4}')
if [ "${free:-0}" -lt 10 ]; then
    echo "Z5-boot: disk under 10 GB, refusing to boot" >&2
    exit 2
fi

SLOT=""
cleanup() {
    if [ -n "$SLOT" ]; then
        rm -f "$COORD/$SLOT/owner"
        rmdir "$COORD/$SLOT" 2>/dev/null || true
    fi
    # Heavy artifacts are recorded as text in the handoff, not kept.
    rm -rf "$ROOT/$OUT/root.img" "$ROOT/$OUT/vars.fd" \
           "$ROOT/$OUT/fat" "$ROOT/$OUT/root" 2>/dev/null || true
}
trap cleanup EXIT HUP INT TERM

until mkdir "$COORD/bootslot.1" 2>/dev/null \
   || mkdir "$COORD/bootslot.2" 2>/dev/null \
   || mkdir "$COORD/bootslot.3" 2>/dev/null; do
    sleep 20
done
for n in 1 2 3; do
    if [ ! -f "$COORD/bootslot.$n/owner" ] 2>/dev/null; then
        SLOT=bootslot.$n
        echo "Z5 $(date +%s)" > "$COORD/$SLOT/owner"
        break
    fi
done
[ -n "$SLOT" ] || { echo "Z5-boot: no free slot" >&2; exit 2; }

sh "$ROOT/tools/xnu-boot.sh" --fast --secs 600 --stop-on 'MU-SHELL-LATE-56' --out "$OUT" "$@"
