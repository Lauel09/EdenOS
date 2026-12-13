#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
MODE=${1:-host}
WANT=${2:-all}
T=/tmp/k4
rm -rf "$T"
mkdir -p "$T"

if [ "$MODE" = host ]; then
    ASSET=$ROOT/out/K4/host
    HOSTFILE=$ROOT/tools/tests/K4-probe.host.txt
else
    ASSET=/usr/local/share/K4
    HOSTFILE=$ASSET/host.txt
fi
CHECKS="pagein cxxfirst killbuiltin pattern exitstatus stress"

echo "K4-PROBE mode=$MODE check=$WANT"

sec_pagein() {
    "$ASSET/K4pagein" "$T"
    echo "pagein-rc=$?"
}

sec_cxxfirst() {
    n=0
    i=0
    while [ $i -lt 10 ]; do
        "$ASSET/K4cxx" > "$T/cxx.out" 2>&1 & P=$!
        t=0
        while [ $t -lt 10 ] && kill -0 $P 2>/dev/null; do sleep 1; t=$((t+1)); done
        if kill -0 $P 2>/dev/null; then
            kill -9 $P 2>/dev/null
            wait $P 2>/dev/null
            echo "cxxfirst-run$i: TIMEOUT"
        else
            wait $P 2>/dev/null
            if [ $? -eq 0 ] && grep -q '^K4CXX-OK$' "$T/cxx.out"; then
                n=$((n+1))
            fi
        fi
        i=$((i+1))
    done
    echo "cxxfirst-ok=$n/10"
}

sec_killbuiltin() {
    ( sleep 5 ) & P=$!
    kill -0 $P 2>/dev/null; echo "kill0-alive=$?"
    kill -0 $P 2>/dev/null; echo "kill0-alive2=$?"
    kill -9 $P 2>/dev/null; echo "kill9-rc=$?"
    wait $P 2>/dev/null; echo "kill9-wait=$?"
    ( sleep 5 ) & P=$!
    kill -TERM $P 2>/dev/null; echo "killTERM-rc=$?"
    wait $P 2>/dev/null; echo "killTERM-wait=$?"
    ( sleep 5 ) & P=$!
    kill -s TERM $P 2>/dev/null; echo "kill-sTERM-rc=$?"
    wait $P 2>/dev/null; echo "kill-sTERM-wait=$?"
    ( sleep 5 ) & P=$!
    kill -s 9 $P 2>/dev/null; echo "kill-s9-rc=$?"
    wait $P 2>/dev/null; echo "kill-s9-wait=$?"
    kill -0 999999 2>/dev/null; echo "kill0-dead=$?"
    kill -l 9
    kill -l 15
    ( sleep 1 ) &
    kill -0 $! 2>/dev/null; echo "kill0-lastbg=$?"
    wait 2>/dev/null
    echo "killbuiltin-done"
}

sec_pattern() {
    ok=0
    i=0
    while [ $i -lt 15 ]; do
        ( eval "echo pat-$i; exit 3" ) > "$T/pat.out" 2>&1 & P=$!
        n=0
        while [ $n -lt 200 ] && kill -0 $P 2>/dev/null; do n=$((n+1)); done
        if kill -0 $P 2>/dev/null; then
            kill -9 $P 2>/dev/null
            wait $P 2>/dev/null
            prc=137
        else
            wait $P 2>/dev/null
            prc=$?
        fi
        got=$(cat "$T/pat.out" 2>/dev/null)
        if [ "$prc" = 3 ] && [ "$got" = "pat-$i" ]; then
            ok=$((ok+1))
        fi
        i=$((i+1))
    done
    echo "pattern-ok=$ok/15"
}

sec_exitstatus() {
    ( exit 7 ) & P=$!
    wait $P 2>/dev/null; echo "bg-exit7=$?"
    ( sleep 1; exit 2 ) & P=$!
    wait $P 2>/dev/null; echo "bg-sleep-exit2=$?"
    sh -c 'exit 5'; echo "fg-sh-exit5=$?"
    ( echo bg-echo ) > "$T/bg.out" 2>&1 & P=$!
    wait $P 2>/dev/null; echo "bg-echo-rc=$?"
    echo "bg-echo-file: $(cat "$T/bg.out" 2>/dev/null)"
    echo fore-echo > "$T/fg.out"
    echo "fg-echo-file: $(cat "$T/fg.out" 2>/dev/null)"
}

sec_stress() {
    "$ASSET/K4stress" "$T"
    echo "stress-rc=$?"
}

: > "$T/all.out"
for c in $CHECKS; do
    [ "$WANT" = all ] || [ "$WANT" = "$c" ] || continue
    echo "K4-BEGIN $c" >> "$T/all.out"
    eval "sec_$c" >> "$T/all.out" 2>&1
    echo "K4-END $c" >> "$T/all.out"
done
cat "$T/all.out"

if [ "$MODE" = host ]; then
    exit 0
fi

fail=0
for c in $CHECKS; do
    [ "$WANT" = all ] || [ "$WANT" = "$c" ] || continue
    awk -v n="$c" '$0=="K4-BEGIN "n{f=1;next} $1=="K4-END"&&$2==n{f=0} f' "$HOSTFILE" > "$T/host.$c"
    awk -v n="$c" '$0=="K4-BEGIN "n{f=1;next} $1=="K4-END"&&$2==n{f=0} f' "$T/all.out" > "$T/guest.$c"
    if awk 'NR==FNR{h[FNR]=$0;n=FNR;next} $0!=h[FNR]{bad=1} END{exit (bad || FNR!=n)}' "$T/host.$c" "$T/guest.$c"; then
        echo "K4-$c: PASS"
    else
        fail=1
        echo "K4-$c: FAIL"
        awk 'NR==FNR{h[FNR]=$0;next} $0!=h[FNR]{printf "K4-DIFF host : %s\nK4-DIFF guest: %s\n", h[FNR], $0; exit}' "$T/host.$c" "$T/guest.$c"
        echo "K4-GUEST-DUMP $c lines=$(wc -l < "$T/guest.$c")"
    fi
done
[ "$fail" = 0 ] && echo "K4-RESULT: PASS" || echo "K4-RESULT: FAIL"
echo "K4-PROBE end"
exit 0
