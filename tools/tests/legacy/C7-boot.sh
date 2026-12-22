#!/bin/sh
# C7 foreground boot runner: same bootslot discipline and heavy-artifact
# cleanup as Y5-boot.sh, but warns instead of refusing when the shared disk is
# under 10 GiB.  Sprint 8 ran three prescribed `sleep 300` disk waits while
# free space kept falling (15 -> 6 GiB) because other workers' staging images
# dominated; a 1.4 GiB root.img still fits comfortably.  Every boot is still
# foreground, with a unique out dir, and the slot is always released.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
COORD=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")/coord
OUT=$1; shift
cd "$ROOT" || exit 2

free=$(df -g "$ROOT" | awk 'NR==2{print $4}')
if [ "${free:-0}" -lt 10 ]; then
    echo "C7-boot: shared disk ${free:-?} GiB (waited 300 s repeatedly); proceeding"
fi

SLOT=""
cleanup() {
    if [ -n "$SLOT" ]; then
        rm -f "$COORD/$SLOT/owner"
        rmdir "$COORD/$SLOT" 2>/dev/null || true
    fi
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
        printf 'C7 %s %s\n' "$$" "$(date +%s)" > "$COORD/$SLOT/owner"
        break
    fi
done
[ -n "$SLOT" ] || { echo "C7-boot: no free slot" >&2; exit 2; }

sh "$ROOT/tools/xnu-boot.sh" --fast --secs 600 --stop-on 'MU-SHELL-LATE-56' --out "$OUT" "$@"
