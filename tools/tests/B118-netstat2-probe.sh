#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# B118 netstat probe 2: remaining sections. -I bogus is pinned exactly;
# -m and -I lo0 -n are pinned line-for-line with counter digits collapsed
# (pool sizes and packet counts are machine state, wording and row set
# are not).
set -u
N=${NETSTAT:-/usr/sbin/netstat}
mode=${1:-check}

T=$(mktemp -d "${TMPDIR:-/tmp}/b118ns2.XXXXXX")
trap 'rm -rf "$T"' EXIT

norm() {
	sed -e 's/[[:space:]]*$//' -e '/^$/d' | awk '
	/^[0-9]+\/[0-9]+ mbufs in use:$/ { print "N/N mbufs in use:"; next }
	/^[[:space:]]+[0-9]+ mbufs allocated to / { next }
	/^[0-9]+\/[0-9]+ mbuf [0-9]+KB clusters in use$/ { print "N/N mbuf NKB clusters in use"; next }
	/^[0-9]+ KB allocated to network / { print "N KB allocated to network N.N% in use"; next }
	/^[0-9]+ requests for memory / { next }
	/^[0-9]+ requests for memory delayed$/ { print "N requests for memory delayed"; next }
	/^[0-9]+ requests for memory on hold queue$/ { print "N requests for memory on hold queue"; next }
	/^[0-9]+ calls to drain routines$/ { print "N calls to drain routines"; next }
	{
		n = split($0, f, " ")
		if (f[1] == "Name") { print; next }
		if (f[1] == "lo0") {
			out = "row " f[1] " " f[2] " " f[3]
			if (f[4] !~ /^[0-9]+$/) out = out " " f[4]
			print out
			next
		}
		print
	}'
}

emit() {
	echo "## -I bogus"
	"$N" -I bogus >"$T/o" 2>&1
	echo "rc=$?"
	norm <"$T/o"
	echo "## -m"
	"$N" -m 2>&1 | norm
	echo "## -I lo0 -n"
	"$N" -I lo0 -n 2>&1 | norm
}

if [ "$mode" = gen ]; then
	emit
	exit 0
fi

G=${B118_NETSTAT2_GOLDEN:-}
if [ -z "$G" ]; then
	for c in /usr/local/share/B118/B118-netstat2-golden.txt \
	    "$(dirname "$0")/B118-netstat2-golden.txt"; do
		if [ -f "$c" ]; then G=$c; break; fi
	done
fi
[ -n "$G" ] || { echo "B118-NETSTAT2-GATE FAIL no golden" >&2; exit 1; }

emit >"$T/out" 2>&1
if diff -u "$G" "$T/out" >"$T/diff" 2>&1; then
	echo "B118-NETSTAT2-GATE PASS"
else
	echo "B118-NETSTAT2-GATE FAIL (see diff)"
	head -60 "$T/diff"
	exit 1
fi
