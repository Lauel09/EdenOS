#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# F26 gate: run F26-ca-probe and compare its facts with the committed host
# golden, section by section.  Usage: F26-gate.sh [section ...]
set -u
GOLD=${F26_GOLD:-/usr/local/share/F26/F26-ca.host.txt}
BIN=${F26_PROBE:-/usr/local/bin/F26-ca-probe}
WORK=${F26_WORK:-/usr/local/share/F26/work}
SECTIONS=${*:-text grad repl scroll kf group prop vf mtf timing tx2 px bbox sha}
mkdir -p "$WORK"
GUEST=$WORK/guest.txt
"$BIN" "$WORK" > "$GUEST" 2>&1
status=0
for sec in $SECTIONS; do
    awk -v sec="$sec" '$1=="F26" && $2==sec' "$GOLD" > "$WORK/host.$sec"
    awk -v sec="$sec" '$1=="F26" && $2==sec' "$GUEST" > "$WORK/guest.$sec"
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
        echo "F26 $sec PASS"
    else
        status=1
        echo "F26 $sec FAIL"
        echo "$result" | awk '{ print "F26 diff " $0 }'
    fi
done
if awk '/F26-DONE-42/ { found=1 } END { exit found ? 0 : 1 }' "$GUEST"; then
    echo "F26 done PASS"
else
    status=1
    echo "F26 done FAIL"
fi
if [ $status -ne 0 ]; then
    grep -E '^F26(CRASH|trace)' "$GUEST" 2>/dev/null | tail -n 10 | while IFS= read -r line; do
        echo "F26 diag $line"
    done
fi
if [ $status -eq 0 ]; then echo "F26-GATE PASS"; else echo "F26-GATE FAIL"; fi
exit $status
