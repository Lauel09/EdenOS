#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# C31 section-isolated guest run: one process per probe section so a crash in
# one section still reports every other section.
#   tools/tests/C31-sections.sh [probe] [golden]
set -u
BIN=${1:-/usr/local/bin/C31probe}
GOLD=${2:-/usr/local/share/C31/C31-probe.host.txt}
SECS="info vmprot printf strtod strtol qsort locale strerror iconv fnmatch glob regex"
fail=0
for s in $SECS; do
    out=$("$BIN" --section "$s" --check "$GOLD" 2>&1)
    rc=$?
    res=$(printf '%s\n' "$out" | grep '^C31-RESULT' | tail -1)
    if [ -z "$res" ]; then
        fail=$((fail + 1))
        echo "[$s] CRASH rc=$rc last=$(printf '%s\n' "$out" | tail -1)"
    else
        echo "[$s] $res"
        case $res in *" PASS "*) ;; *) fail=$((fail + 1)) ;; esac
    fi
done
echo "C31-SECTIONS-DONE fail=$fail"
[ "$fail" -eq 0 ]
