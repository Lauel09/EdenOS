#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -u
export LC_ALL=C

HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
OUT=${F127_OUT:-/tmp/f127}
SHARE=/usr/local/share/f127

fail() {
    echo "F127-GATE FAIL $*"
    exit 1
}

mkdir -p "$OUT"

if [ -x /usr/local/bin/f127-transprobe ]; then
    PROBE=/usr/local/bin/f127-transprobe
    GOLD=$SHARE/f127-transprobe.host.txt
else
    PROBE=$OUT/host/f127-transprobe
    GOLD=$HERE/golden/f127-transprobe.host.txt
    [ -x "$PROBE" ] || fail "no probe at $PROBE"
fi
[ -f "$GOLD" ] || fail "missing golden $GOLD"

"$PROBE" > "$OUT/f127-probe-1.txt" 2>&1
rc1=$?
echo "probe rc=$rc1 lines=$(wc -l < "$OUT/f127-probe-1.txt" | tr -d ' ')"
[ $rc1 -eq 0 ] || { tail -n 30 "$OUT/f127-probe-1.txt"; fail "probe exited $rc1"; }

grep -vE '^[0-9]{4}-[0-9]{2}-[0-9]{2} |^\[EDEN-UNIMPL\]|NOT IMPLEMENTED' "$OUT/f127-probe-1.txt" > "$OUT/f127-probe-1f.txt"

awk -v act="$OUT/f127-probe-1f.txt" '
function cmppx(h, a,   ht, at, nh, na, i, j, hp, ap, hc, ac, nc, d, tol) {
    tol = (h ~ /^px8 /) ? 1 : 512
    nh = split(h, ht, " "); na = split(a, at, " ")
    if (nh != na) return 0
    if (ht[1] != at[1] || ht[2] != at[2]) return 0
    for (i = 3; i <= nh; i++) {
        if (ht[i] == at[i]) continue
        split(ht[i], hp, "="); split(at[i], ap, "=")
        if (hp[1] != ap[1]) return 0
        nc = split(hp[2], hc, ",")
        if (nc != split(ap[2], ac, ",")) return 0
        for (j = 1; j <= nc; j++) {
            d = hc[j] - ac[j]
            if (d < 0) d = -d
            if (d > tol) return 0
        }
    }
    return 1
}
BEGIN { while ((getline l < act) > 0) A[++n] = l; eq = 0 }
$0 ~ /^$/ { next }
{ G[++m] = $0 }
END {
    bad = 0
    if (m != n) {
        printf "F127-GATE LINE host=%d guest=%d\n", m, n
        if (n < m) printf "F127-GATE STOPPED before host line %d [%s]\n", n + 1, G[n + 1]
        bad = 1
    }
    for (i = 1; i <= m && i <= n; i++) {
        if (G[i] ~ /^var /) { varc++; continue; }
        if (G[i] ~ /^px8 / || G[i] ~ /^px16 /) {
            if (cmppx(G[i], A[i])) { eq++; continue }
            printf "F127-GATE DIFF host=[%s] guest=[%s]\n", G[i], A[i]
            bad = 1
            continue
        }
        if (G[i] == A[i]) continue
        printf "F127-GATE DIFF host=[%s] guest=[%s]\n", G[i], A[i]
        bad = 1
    }
    printf "F127-MEASURE px=%d eq=%d var=%d\n", m, eq, varc
    if (bad) { print "F127-GATE FAIL"; exit 1 }
    print "F127-GATE PASS"
}' "$GOLD"
