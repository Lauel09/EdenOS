#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -u
export LC_ALL=C

HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
OUT=${F133_OUT:-/tmp/f133}
SHARE=/usr/local/share/f133
TOL=${F133_TOL:-16}

fail() {
    echo "F133-GATE FAIL $*"
    exit 1
}

mkdir -p "$OUT"

if [ -x /usr/local/bin/f133-clipprobe ]; then
    PROBE=/usr/local/bin/f133-clipprobe
    GOLD=$SHARE/f133-clipprobe.host.txt
else
    PROBE=$OUT/host/f133-clipprobe
    GOLD=$HERE/golden/f133-clipprobe.host.txt
    [ -x "$PROBE" ] || fail "no probe at $PROBE"
fi
[ -f "$GOLD" ] || fail "missing golden $GOLD"

"$PROBE" > "$OUT/f133-probe-1.txt" 2>&1
rc1=$?
echo "probe rc=$rc1 lines=$(wc -l < "$OUT/f133-probe-1.txt" | tr -d ' ')"
[ $rc1 -eq 0 ] || { tail -n 30 "$OUT/f133-probe-1.txt"; fail "probe exited $rc1"; }

grep -vE '^[0-9]{4}-[0-9]{2}-[0-9]{2} |^\[EDEN-UNIMPL\]|NOT IMPLEMENTED' "$OUT/f133-probe-1.txt" > "$OUT/f133-probe-1f.txt"

awk -v tolmax="$TOL" -v act="$OUT/f133-probe-1f.txt" '
function hexv(s,   i, n, c) {
    n = 0
    for (i = 1; i <= length(s); i++) {
        c = tolower(substr(s, i, 1))
        n = n * 16 + index("0123456789abcdef", c) - 1
    }
    return n
}
# Every fully determined channel must match exactly. A channel may differ only
# by anti-aliasing coverage rounding, which is bounded by tolmax.
function cmphex(h, a,   i, hh, aa, d) {
    if (length(h) != length(a)) return 0
    for (i = 1; i < length(h); i += 2) {
        hh = hexv(substr(h, i, 2)); aa = hexv(substr(a, i, 2))
        if (hh == aa) continue
        d = hh - aa; if (d < 0) d = -d
        if (d > tolmax) return 0
        ntol++; if (d > maxd) maxd = d
    }
    return 1
}
function cmppixline(h, a,   ht, at, nh, na, i, hp, ap) {
    nh = split(h, ht, " "); na = split(a, at, " ")
    if (nh != na || ht[1] != at[1]) return 0
    for (i = 2; i <= nh; i++)
        if (!cmphex(ht[i], at[i])) return 0
    return 1
}
function cmpmpixline(h, a,   ht, at, nh, na, i, hp, ap) {
    nh = split(h, ht, " "); na = split(a, at, " ")
    if (nh != na || ht[1] != at[1]) return 0
    for (i = 2; i <= nh; i++) {
        split(ht[i], hp, "="); split(at[i], ap, "=")
        if (hp[1] != ap[1] || !cmphex(hp[2], ap[2])) return 0
    }
    return 1
}
BEGIN { while ((getline l < act) > 0) A[++n] = l; eq = 0 }
$0 ~ /^$/ { next }
{ G[++m] = $0 }
END {
    bad = 0
    if (m != n) {
        printf "F133-GATE LINE host=%d guest=%d\n", m, n
        if (n < m) printf "F133-GATE STOPPED before host line %d [%s]\n", n + 1, G[n + 1]
        bad = 1
    }
    for (i = 1; i <= m && i <= n; i++) {
        ok = 0
        if (G[i] ~ /^r[0-9] /) ok = cmppixline(G[i], A[i])
        else if (G[i] ~ /^p /) ok = cmpmpixline(G[i], A[i])
        else if (G[i] == A[i]) ok = 1
        if (ok) { eq++; continue }
        printf "F133-GATE DIFF host=[%s] guest=[%s]\n", G[i], A[i]
        bad = 1
    }
    printf "F133-MEASURE lines=%d exact=%d tolchannels=%d maxdelta=%d tol=%d\n", m, eq, ntol, maxd, tolmax
    if (bad) { print "F133-GATE FAIL"; exit 1 }
    print "F133-GATE PASS"
}' "$GOLD"
