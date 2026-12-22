#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Split a req-run serial log into per-probe outputs and diff against the
# host goldens. usage: F17-diff.sh <serial.log>
set -eu
LOG=$1
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../../.." && pwd -P)
HOST=$ROOT/tools/tests/F17-offscreen/golden
GUE=$ROOT/out/F17/guest
rm -rf "$GUE"
mkdir -p "$GUE"
tr -d '\r' < "$LOG" > "$GUE/serial-clean.txt"
N=$(grep -c '^REQ-BEGIN-' "$GUE/serial-clean.txt" || true)
n=1
while [ "$n" -le "$N" ]; do
    awk -v b="REQ-BEGIN-$n" -v e="REQ-END-$n" 'index($0,b)==1{f=1;next} index($0,e)==1{f=0} f' \
        "$GUE/serial-clean.txt" > "$GUE/slice-$n.txt"
    name=$(grep -m1 -oE '^(IOSURF|CTP|IOP|CGPROBE2?)-BEGIN' "$GUE/slice-$n.txt" 2>/dev/null \
        | sed 's/-BEGIN//' | tr 'A-Z' 'a-z' || true)
    case $name in
        cgprobe) cp "$GUE/slice-$n.txt" "$GUE/cgprobe.txt";;
        cgprobe2) cp "$GUE/slice-$n.txt" "$GUE/cgprobe2.txt";;
        ctp) cp "$GUE/slice-$n.txt" "$GUE/ctprobe.txt";;
        iop) cp "$GUE/slice-$n.txt" "$GUE/ioprobe.txt";;
        iosurf) cp "$GUE/slice-$n.txt" "$GUE/iosurfprobe.txt";;
        *) echo "probe $n: unknown content";;
    esac
    n=$((n + 1))
done
for p in cgprobe cgprobe2 ctprobe ioprobe iosurfprobe; do
    h=$HOST/f17-$p.host.txt
    g=$GUE/$p.txt
    [ -f "$h" ] || continue
    if [ ! -f "$g" ]; then echo "== $p: NO GUEST OUTPUT"; continue; fi
    echo "== $p"
    grep -vE '^PNG64 ' "$h" > "$GUE/$p.host-nopng.txt"
    grep -vE '^PNG64 ' "$g" > "$GUE/$p.guest-nopng.txt"
    diff -u "$GUE/$p.host-nopng.txt" "$GUE/$p.guest-nopng.txt" | tail -n +3 | head -60 || true
    case $p in
        cgprobe|cgprobe2)
            echo "-- $p png compare"
            python3 "$ROOT/tools/tests/F17-offscreen/F17-compare.py" "$h" "$g" "$GUE/png-$p" | grep -vE '^(H|G) IOSURF' | head -40 || true;;
    esac
done
