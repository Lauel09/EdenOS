#!/bin/sh
# W5 helper: run the clean-boot gate under a shared QEMU bootslot lock.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
COORD=/Users/ariya/Documents/ravyn-os-test/coord
OUT=${1:-out/W5-cleanboot}
cd "$ROOT" || exit 2
SLOT=""
cleanup() {
    [ -z "$SLOT" ] || { rm -f "$COORD/$SLOT/owner"; rmdir "$COORD/$SLOT" 2>/dev/null || true; }
}
trap cleanup EXIT HUP INT TERM
until mkdir "$COORD/bootslot.1" 2>/dev/null || mkdir "$COORD/bootslot.2" 2>/dev/null; do
    sleep 20
done
if [ -f "$COORD/bootslot.1/owner" ] 2>/dev/null; then SLOT=bootslot.2; else SLOT=bootslot.1; fi
echo W5 > "$COORD/$SLOT/owner"
sh "$HERE/w5-cleanboot.sh" "$OUT"
