#!/bin/sh
# Z5: run a boot command in the FOREGROUND while holding one shared bootslot.
# Usage: sh tools/tests/Z5-with-slot.sh <log-label> <command> [args...]
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
COORD=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")/coord
LABEL=$1; shift
cd "$ROOT" || exit 2

SLOT=""
cleanup() {
    if [ -n "$SLOT" ]; then
        rm -f "$COORD/$SLOT/owner"
        rmdir "$COORD/$SLOT" 2>/dev/null || true
    fi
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
        echo "Z5-$LABEL $(date +%s)" > "$COORD/$SLOT/owner"
        break
    fi
done
[ -n "$SLOT" ] || { echo "Z5-with-slot: no free slot" >&2; exit 2; }
echo "Z5-with-slot: using $SLOT for $LABEL"
"$@"
