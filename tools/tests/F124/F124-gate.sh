#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -u
export LC_ALL=C

HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
ROOT=$(CDPATH= cd -- "$HERE/../../.." && pwd -P)
OUT=${F124_OUT:-$ROOT/out/F124}
SHARE=/usr/local/share/f124

fail() {
    echo "F124-GATE FAIL $*"
    exit 1
}

mkdir -p "$OUT"

if [ -x /usr/local/bin/f124-iccprobe ]; then
    PROBE=/usr/local/bin/f124-iccprobe
    PROFDIR=$SHARE/profiles
    GOLD=$SHARE/f124-iccprobe.host.txt
else
    PROBE=$OUT/host/f124-iccprobe
    PROFDIR=$OUT/profiles
    GOLD=$HERE/golden/f124-iccprobe.host.txt
    [ -x "$PROBE" ] || fail "no probe at $PROBE"
fi

[ -d "$PROFDIR" ] || fail "missing profiles $PROFDIR"
[ -f "$GOLD" ] || fail "missing golden $GOLD"

"$PROBE" "$PROFDIR" > "$OUT/f124-probe-1.txt" 2>&1
rc1=$?
echo "probe rc=$rc1 lines=$(wc -l < "$OUT/f124-probe-1.txt" | tr -d ' ')"
[ $rc1 -eq 0 ] || { tail -n 30 "$OUT/f124-probe-1.txt"; fail "probe exited $rc1"; }

grep -vE '^[0-9]{4}-[0-9]{2}-[0-9]{2} |^\[EDEN-UNIMPL\]|NOT IMPLEMENTED' "$OUT/f124-probe-1.txt" > "$OUT/f124-probe-1f.txt"

awk -v act="$OUT/f124-probe-1f.txt" '
BEGIN { while ((getline l < act) > 0) A[++n] = l; eqs = "" }
$0 ~ /^$/ { next }
{ G[++m] = $0 }
END {
    bad = 0
    if (m != n) {
        printf "F124-GATE LINE host=%d guest=%d\n", m, n
        if (n < m) printf "F124-GATE STOPPED before host line %d [%s]\n", n + 1, G[n + 1]
        bad = 1
    }
    vi = 0
    for (i = 1; i <= m && i <= n; i++) {
        if (G[i] ~ /^var /) {
            vi++
            hg = substr(G[i], 5)
            ag = (A[i] ~ /^var /) ? substr(A[i], 5) : A[i]
            eqs = eqs (hg == ag ? "1" : "0")
            continue
        }
        if (G[i] == A[i]) continue
        printf "F124-GATE DIFF host=[%s] guest=[%s]\n", G[i], A[i]
        bad = 1
    }
    printf "F124-MEASURE n=%d eq=%s\n", vi, eqs
    if (bad) { print "F124-GATE FAIL"; exit 1 }
    print "F124-GATE PASS"
}' "$GOLD"
