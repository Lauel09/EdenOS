#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
COORD=$ROOT/../coord
_deadline=$(( $(date +%s) + 1800 ))
until mkdir "$COORD/buildlock" 2>/dev/null; do
    [ "$(date +%s)" -lt "$_deadline" ] || { echo "F5-stage-probe: FAIL buildlock busy" >&2; exit 1; }
    sleep 2
done
printf 'F5 %s F5-stage-probe\n' "$$" > "$COORD/buildlock/owner"
trap 'rm -rf "$COORD/buildlock"' EXIT INT TERM
sh "$ROOT/tools/tests/objc-initialize/build-probe-guest.sh"
