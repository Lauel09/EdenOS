#!/bin/sh
# A0 regression floor: run drawshot.sh + wsdrawshot.sh under one borrowed boot
# slot (neither script takes a lock itself).  The multi-user login boot uses
# X1-mulogin.sh, which takes its own slot.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
COORD=$(sh "$ROOT/tools/find-rt.sh" "$ROOT")/coord
cd "$ROOT" || exit 1

SLOT=
release() {
    if [ -n "$SLOT" ]; then
        rm -f "$COORD/$SLOT/owner" 2>/dev/null || true
        rmdir "$COORD/$SLOT" 2>/dev/null || true
        SLOT=
    fi
}
trap release EXIT HUP INT TERM
while :; do
    if mkdir "$COORD/bootslot.1" 2>/dev/null; then SLOT=bootslot.1; break; fi
    if mkdir "$COORD/bootslot.2" 2>/dev/null; then SLOT=bootslot.2; break; fi
    if mkdir "$COORD/bootslot.3" 2>/dev/null; then SLOT=bootslot.3; break; fi
    sleep 0.5
done
printf 'A0 %s %s regfloor\n' "$$" "$(date +%s)" > "$COORD/$SLOT/owner"

rc=0
[ "${A0_SKIP_DRAW:-0}" = 1 ] || sh tools/tests/drawshot.sh out/A0-drawshot || rc=1
sh tools/tests/wsdrawshot.sh out/A0-wsdrawshot || rc=1
release
trap - EXIT HUP INT TERM
exit "$rc"
