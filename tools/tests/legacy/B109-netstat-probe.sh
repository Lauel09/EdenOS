#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -u
N=${NETSTAT:-/usr/sbin/netstat}
mode=${1:-check}

T=$(mktemp -d "${TMPDIR:-/tmp}/b109.XXXXXX")
trap 'rm -rf "$T"' EXIT

norm() {
	awk '
	function normword(w) {
		if (w ~ /ies$/) w = substr(w, 1, length(w) - 3) "y"
		if (w ~ /s$/) w = substr(w, 1, length(w) - 1)
		if (w ~ /e$/) w = substr(w, 1, length(w) - 1)
		return w
	}
	$0 !~ /^\t/ { print; next }
	/^\t\t[^ \t][^:]*: [0-9]+$/ { next }
	/^\t\t\t[A-Za-z0-9._]+= [0-9]+$/ { next }
	/^\t\ttwo or more mbuf:$/ { next }
	/AccECN|RACK recovery|FIN_WAIT timeout drop|CE received in ACE/ { next }
	{
		line = $0
		gsub(/[0-9]+/, "N", line)
		out = ""; rest = line
		while (match(rest, /[A-Za-z]+/)) {
			w = substr(rest, RSTART, RLENGTH)
			out = out substr(rest, 1, RSTART - 1) normword(w)
			rest = substr(rest, RSTART + RLENGTH)
		}
		print out rest
	}'
}

emit() {
	ping -c 1 127.0.0.1 >/dev/null 2>&1
	ping6 -c 1 ::1 >/dev/null 2>&1
	for p in tcp udp ip icmp igmp ip6 icmp6; do
		echo "## netstat -s -p $p"
		"$N" -s -p "$p" > "$T/o" 2>&1
		rc=$?
		norm < "$T/o"
		echo "## rc=$rc"
	done
}

if [ "$mode" = gen ]; then
	emit
	exit 0
fi

G=${B109_NETSTAT_GOLDEN:-}
if [ -z "$G" ]; then
	for c in /usr/local/share/B109/B109-netstat-golden.txt \
	    "$(dirname "$0")/B109-netstat-golden.txt"; do
		if [ -f "$c" ]; then G=$c; break; fi
	done
fi
[ -n "$G" ] || { echo "B109-NETSTAT-GATE FAIL no golden" >&2; exit 1; }

emit > "$T/out" 2>&1

if [ "$mode" = exact ]; then
	if diff -u "$G" "$T/out" > "$T/diff" 2>&1; then
		echo "B109-NETSTAT-GATE PASS"
	else
		echo "B109-NETSTAT-GATE FAIL (see diff)"
		head -60 "$T/diff"
		exit 1
	fi
	exit 0
fi

awk '
function sec(line) {
	sub(/^## netstat -s -p /, "", line)
	return line
}
FNR == NR {
	if ($0 ~ /^## netstat -s -p /) { cur = sec($0); order[++ns] = cur; next }
	if ($0 ~ /^## rc=/ || $0 == "") next
	if (cur != "") gold[cur, ++gn[cur]] = $0
	next
}
{
	if ($0 ~ /^## netstat -s -p /) { cur = sec($0); seen[cur]++; next }
	if ($0 ~ /^## rc=/) { rc[cur] = $0; next }
	if ($0 == "") next
	j = pos[cur]
	while (j < gn[cur] && gold[cur, j + 1] != $0) j++
	if (j >= gn[cur]) {
		if (bad[cur]++ < 5) print "BAD " cur ": " $0
		next
	}
	pos[cur] = j + 1
	ok[cur]++
}
END {
	errs = 0
	for (i = 1; i <= ns; i++) {
		p = order[i]
		if (!(p in seen)) { print "MISSING section " p; errs++; continue }
		if (rc[p] != "## rc=0") { print "BAD rc " p " " rc[p]; errs++ }
		if (bad[p]) { print "BAD lines " p " " bad[p]; errs++ }
		if (ok[p] < 1) { print "EMPTY section " p; errs++ }
		else print "SECTION " p " ok " ok[p]
	}
	print errs ? "B109-NETSTAT-GATE FAIL" : "B109-NETSTAT-GATE PASS"
	exit errs ? 1 : 0
}' "$G" "$T/out"
