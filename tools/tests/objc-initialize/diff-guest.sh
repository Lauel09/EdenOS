#!/bin/sh
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
LOG=${1:?usage: diff-guest.sh <guest-log-or-serial>}
REF=$HERE/objcinitprobe.host.txt
TMP=${TMPDIR:-/tmp}/objcinitprobe-guest.$$
trap 'rm -f "$TMP"' EXIT INT TERM
tr -d '\r' < "$LOG" | awk '{print} /^OBJCINIT-END/{exit}' | grep -E '^(OBJCINIT-BEGIN|OBJCINIT-END|nsbundle exists=|mutablearray count=|nsobject nonnull=|nsstring nonnull=|nsarray nonnull=|cfarray nonnull=|cfdict nonnull=|cfstring nonnull=|cfnumber nonnull=|NSStringFromClass |nsarray kind)' > "$TMP"
if diff -u "$REF" "$TMP"; then
    echo "F5-DIFF: host-vs-guest DIFF-EMPTY"
    exit 0
fi
echo "F5-DIFF: differences above (host reference $REF)"
exit 1
