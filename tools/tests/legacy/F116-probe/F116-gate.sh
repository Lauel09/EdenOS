#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# F116 gate: the guest probe output must equal the macOS host golden line by
# line.  var lines are not gated; a bitstring reports which var lines match.
probe=/usr/local/bin/F116-ca-probe
gold=/usr/local/share/F116/F116-ca.host.txt
act=/tmp/f116-act.$$
raw=/tmp/f116-raw.$$
err=/tmp/f116-err.$$
trap 'rm -f "$act" "$raw" "$err"' EXIT INT TERM
if [ ! -x "$probe" ] || [ ! -f "$gold" ]; then
    echo "F116-GATE FAIL missing probe or golden"
    exit 1
fi
rc=0
"$probe" > "$raw" 2>"$err" || rc=$?
awk 'NF' "$raw" > "$act"
awk -v act="$act" -v rc="$rc" '
BEGIN { while ((getline l < act) > 0) A[++n] = l; eqs = "" }
$0 ~ /^$/ { next }
{ G[++m] = $0 }
END {
    bad = 0
    if (m != n) {
        printf "F116-GATE LINE host=%d guest=%d\n", m, n
        if (n < m) printf "F116-GATE STOPPED before host line %d [%s]\n", n + 1, G[n + 1]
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
        printf "F116-GATE DIFF host=[%s] guest=[%s]\n", G[i], A[i]
        bad = 1
    }
    printf "F116-MEASURE n=%d eq=%s\n", vi, eqs
    printf "F116-CAPROBE probe-rc=%d\n", rc
    if (bad) { print "F116-GATE FAIL"; exit 1 }
    printf "F116-GATE PASS checks=%d\n", m - vi
}' "$gold"
