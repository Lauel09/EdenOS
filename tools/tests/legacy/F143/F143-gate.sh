#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -u
export LC_ALL=C

HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd -P)
OUT=${F143_OUT:-/tmp/f143}
SHARE=/usr/local/share/f143
TOL=${F143_TOL:-16}
VERBOSE=${F143_VERBOSE:-0}
SECTOL=${F143_SECTOL:-""}

fail() {
    echo "F143-GATE FAIL $*"
    exit 1
}

mkdir -p "$OUT"

if [ -x /usr/local/bin/f143-probe ]; then
    PROBE=/usr/local/bin/f143-probe
    GOLD=$SHARE/f143-probe.host.txt
else
    PROBE=$OUT/host/f143-probe
    GOLD=$HERE/golden/f143-probe.host.txt
    [ -x "$PROBE" ] || fail "no probe at $PROBE"
fi
[ -f "$GOLD" ] || fail "missing golden $GOLD"

if [ -n "${F143_GUEST:-}" ]; then
    cp "$F143_GUEST" "$OUT/f143-probe-1.txt"
else
    "$PROBE" > "$OUT/f143-probe-1.txt" 2>&1
fi
rc1=$?
echo "probe rc=$rc1 lines=$(wc -l < "$OUT/f143-probe-1.txt" | tr -d ' ')"
[ $rc1 -eq 0 ] || { tail -n 30 "$OUT/f143-probe-1.txt"; fail "probe exited $rc1"; }

grep -vE '^[0-9]{4}-[0-9]{2}-[0-9]{2} |^\[EDEN-UNIMPL\]|NOT IMPLEMENTED' "$OUT/f143-probe-1.txt" > "$OUT/f143-probe-1f.txt"

awk -v tolmax="$TOL" -v sectol="$SECTOL" -v verbose="$VERBOSE" -v act="$OUT/f143-probe-1f.txt" '
function hexv(s,   i, n, c) {
    n = 0
    for (i = 1; i <= length(s); i++) {
        c = tolower(substr(s, i, 1))
        n = n * 16 + index("0123456789abcdef", c) - 1
    }
    return n
}
function cmphex(h, a, tol,   i, hh, aa, d) {
    if (length(h) != length(a)) return 0
    for (i = 1; i < length(h); i += 2) {
        hh = hexv(substr(h, i, 2)); aa = hexv(substr(a, i, 2))
        if (hh == aa) continue
        d = hh - aa; if (d < 0) d = -d
        if (d > tol) return 0
        ntol++; if (d > maxd) maxd = d
        if (d > maxdS[sec]) maxdS[sec] = d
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
function ispix(l) { return l ~ /^r[0-9]+ / }
function record(sec, h, a,   ok) {
    ok = 0
    if (h == "") { extraS[sec]++; badS[sec]++; fail = 1
        if (verbose || shown[sec] < 3) { printf "F143-EXTRA %s guest=[%s]\n", sec, a; shown[sec]++ }
        return
    }
    if (a == "") { missS[sec]++; badS[sec]++; fail = 1
        if (verbose || shown[sec] < 3) { printf "F143-MISS %s host=[%s]\n", sec, h; shown[sec]++ }
        return
    }
    if (ispix(h) && ispix(a)) ok = cmppixline(h, a, tolfor(sec))
    else if (h == a) ok = 1
    if (ok) { eq++; return }
    badS[sec]++; fail = 1
    if (verbose || shown[sec] < 3) {
        printf "F143-DIFF %s host=[%s] guest=[%s]\n", sec, h, a
        shown[sec]++
    }
}
BEGIN {
    ns = split(sectol, sp, " ")
    for (i = 1; i <= ns; i++)
        if (split(sp[i], kv, ":") == 2) SM[kv[1]] = kv[2] + 0
    while ((getline l < act) > 0) if (l != "") A[++n] = l
    m = 0
}
$0 ~ /^$/ { next }
{ G[++m] = $0 }
END {
    fail = 0; eq = 0; ntol = 0; maxd = 0
    hn = 0
    for (i = 1; i <= m; i++) if (G[i] ~ /^sec /) { hn++; Hname[hn] = substr(G[i], 5); Hstart[hn] = i + 1 }
    for (i = 1; i <= hn; i++) Hend[i] = (i < hn) ? Hstart[i + 1] - 2 : m
    an = 0
    for (i = 1; i <= n; i++) if (A[i] ~ /^sec /) { an++; Aname[an] = substr(A[i], 5); Astart[an] = i + 1 }
    for (i = 1; i <= an; i++) Aend[i] = (i < an) ? Astart[i + 1] - 2 : n
    for (i = 1; i <= an; i++) Amap[Aname[i]] = (Aname[i] in Amap) ? Amap[Aname[i]] : i
    for (h = 1; h <= hn; h++) {
        sec = Hname[h]
        g = (sec in Amap) ? Amap[sec] : 0
        if (g) eq++
        else { missS[sec]++; badS[sec]++; fail = 1 }
        hl = Hend[h] - Hstart[h] + 1; if (hl < 0) hl = 0
        al = g ? Aend[g] - Astart[g] + 1 : 0; if (al < 0) al = 0
        L = (hl > al) ? hl : al
        for (j = 0; j < L; j++) {
            hline = (j < hl) ? G[Hstart[h] + j] : ""
            aline = (g && j < al) ? A[Astart[g] + j] : ""
            record(sec, hline, aline)
        }
        if (g) Agot[g] = 1
    }
    for (g = 1; g <= an; g++) if (!(g in Agot)) {
        sec = Aname[g]
        for (j = Astart[g]; j <= Aend[g]; j++) { extraS[sec]++; fail = 1 }
        printf "F143-EXTRA-SEC %s lines=%d\n", sec, Aend[g] - Astart[g] + 1
    }
    for (h = 1; h <= hn; h++) {
        sec = Hname[h]
        if (badS[sec])
            printf "F143-SEC %s bad=%d max=%d miss=%d extra=%d\n", sec, badS[sec], maxdS[sec], missS[sec], extraS[sec]
    }
    printf "F143-MEASURE host=%d guest=%d exact=%d tolchannels=%d maxdelta=%d tol=%d\n", m, n, eq, ntol, maxd, tolmax
    if (fail) { print "F143-GATE FAIL"; exit 1 }
    print "F143-GATE PASS"
}' "$GOLD"
