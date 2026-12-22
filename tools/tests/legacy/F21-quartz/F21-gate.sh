#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# F21 gate: run F21-ca-probe and compare its facts with the committed host
# golden, section by section.  Usage: F21-gate.sh [section ...]
set -u
GOLD=${F21_GOLD:-/usr/local/share/F21/F21-ca.host.txt}
BIN=${F21_PROBE:-/usr/local/bin/F21-ca-probe}
WORK=${F21_WORK:-/usr/local/share/F21/png}
SECTIONS=${*:-geom xform tree shape time mtf anim tx px bbox sha png}
mkdir -p "$WORK"
GUEST=$WORK/guest.txt
"$BIN" "$WORK" > "$GUEST" 2>&1
status=0
for sec in $SECTIONS; do
    awk -v sec="$sec" '$1=="F21" && $2==sec' "$GOLD" > "$WORK/host.$sec"
    awk -v sec="$sec" '$1=="F21" && $2==sec' "$GUEST" > "$WORK/guest.$sec"
    result=$(awk '
        NR==FNR { h[FNR]=$0; n=FNR; next }
        { g[FNR]=$0; m=FNR }
        END {
            if (n != m) { print "count " n " vs " m; exit }
            d=0
            for (i=1; i<=n && d<6; i++)
                if (h[i] != g[i]) { print "host: " h[i]; print "guest: " g[i]; d++ }
            if (d == 0 && n == m) print "ok"
        }' "$WORK/host.$sec" "$WORK/guest.$sec")
    if [ -s "$WORK/host.$sec" ] && [ "$result" = "ok" ]; then
        echo "F21 $sec PASS"
    else
        status=1
        echo "F21 $sec FAIL"
        echo "$result" | awk '{ print "F21 diff " $0 }'
    fi
done
if awk '/F21-DONE-42/ { found=1 } END { exit found ? 0 : 1 }' "$GUEST"; then
    echo "F21 done PASS"
else
    status=1
    echo "F21 done FAIL"
fi
if [ $status -ne 0 ]; then
    grep -E '^F21(CRASH|trace)' "$GUEST" 2>/dev/null | tail -n 10 | while IFS= read -r line; do
        echo "F21 diag $line"
    done
fi
if [ $status -eq 0 ]; then echo "F21-GATE PASS"; else echo "F21-GATE FAIL"; fi
exit $status
