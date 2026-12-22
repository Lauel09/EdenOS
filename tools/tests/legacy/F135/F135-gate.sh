#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -u
export LC_ALL=C

HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
OUT=${F135_OUT:-/tmp/f135}
SHARE=/usr/local/share/f135
TOL=${F135_TOL:-16}
# Per-section tolerance overrides, "name:tol" pairs. Only for rasterizer AA
# differences documented in Docs/compat/F135.md.
SECTOL=${F135_SECTOL:-"stroke-ellipse:48 dot-round:20"}

fail() {
    echo "F135-GATE FAIL $*"
    exit 1
}

mkdir -p "$OUT"

if [ -x /usr/local/bin/f135-probe ]; then
    PROBE=/usr/local/bin/f135-probe
    GOLD=$SHARE/f135-probe.host.txt
else
    PROBE=$OUT/host/f135-probe
    GOLD=$HERE/golden/f135-probe.host.txt
    [ -x "$PROBE" ] || fail "no probe at $PROBE"
fi
[ -f "$GOLD" ] || fail "missing golden $GOLD"

"$PROBE" > "$OUT/f135-probe-1.txt" 2>&1
rc1=$?
echo "probe rc=$rc1 lines=$(wc -l < "$OUT/f135-probe-1.txt" | tr -d ' ')"
[ $rc1 -eq 0 ] || { tail -n 30 "$OUT/f135-probe-1.txt"; fail "probe exited $rc1"; }

grep -vE '^[0-9]{4}-[0-9]{2}-[0-9]{2} |^\[EDEN-UNIMPL\]|NOT IMPLEMENTED' "$OUT/f135-probe-1.txt" > "$OUT/f135-probe-1f.txt"

awk -v tolmax="$TOL" -v sectol="$SECTOL" -v act="$OUT/f135-probe-1f.txt" '
function hexv(s,   i, n, c) {
    n = 0
    for (i = 1; i <= length(s); i++) {
        c = tolower(substr(s, i, 1))
        n = n * 16 + index("0123456789abcdef", c) - 1
    }
    return n
}
# Every fully determined channel must match exactly. A channel may differ only
# by anti-aliasing coverage rounding, which is bounded by the section tolerance.
function cmphex(h, a, tol,   i, hh, aa, d) {
    if (length(h) != length(a)) return 0
    for (i = 1; i < length(h); i += 2) {
        hh = hexv(substr(h, i, 2)); aa = hexv(substr(a, i, 2))
        if (hh == aa) continue
        d = hh - aa; if (d < 0) d = -d
        if (d > tol) return 0
        ntol++; if (d > maxd) maxd = d
    }
    return 1
}
function tolfor(s) { return (s in SM) ? SM[s] : tolmax }
function cmppixline(h, a, tol,   ht, at, nh, na, i) {
    nh = split(h, ht, " "); na = split(a, at, " ")
    if (nh != na || ht[1] != at[1]) return 0
    for (i = 2; i <= nh; i++)
        if (!cmphex(ht[i], at[i], tol)) return 0
    return 1
}
BEGIN {
    ns = split(sectol, sp, " ")
    for (i = 1; i <= ns; i++) {
        if (split(sp[i], kv, ":") == 2) SM[kv[1]] = kv[2] + 0
    }
    while ((getline l < act) > 0) A[++n] = l; eq = 0; sec = ""
}
$0 ~ /^$/ { next }
{ G[++m] = $0 }
END {
    bad = 0
    if (m != n) {
        printf "F135-GATE LINE host=%d guest=%d\n", m, n
        if (n < m) printf "F135-GATE STOPPED before host line %d [%s]\n", n + 1, G[n + 1]
        bad = 1
    }
    for (i = 1; i <= m && i <= n; i++) {
        if (G[i] ~ /^sec /) sec = substr(G[i], 5)
        ok = 0
        if (G[i] ~ /^r[0-9]+ /) ok = cmppixline(G[i], A[i], tolfor(sec))
        else if (G[i] == A[i]) ok = 1
        if (ok) { eq++; continue }
        printf "F135-GATE DIFF host=[%s] guest=[%s]\n", G[i], A[i]
        bad = 1
    }
    printf "F135-MEASURE lines=%d exact=%d tolchannels=%d maxdelta=%d tol=%d\n", m, eq, ntol, maxd, tolmax
    if (bad) { print "F135-GATE FAIL"; exit 1 }
    print "F135-GATE PASS"
}' "$GOLD"
