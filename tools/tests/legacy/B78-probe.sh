#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# B78 probe - netstat routing table report vs the macOS host golden.
#   host: NETSTAT=/usr/sbin/netstat sh B78-probe.sh gen > B78-golden.txt
#   guest gate: B78-probe.sh  (NETSTAT defaults to /usr/sbin/netstat)
#
# The routing table itself differs between machines; the columns have fixed
# widths, so the header and the loopback host routes are byte-comparable.
# The 127/8 subnet route is excluded: configd/IPMonitor installs it at runtime
# on a fully booted macOS (ip_plugin.c RTF_UP|RTF_STATIC|RTF_CLONING), and the
# warm guest test shell runs no configd. See Docs/compat/B78.md.
set -u
N=${NETSTAT:-/usr/sbin/netstat}
mode=${1:-check}

rn() {
	echo "## -rn -f $1"
	out=$("$N" -rn -f "$1" 2>&1)
	rc=$?
	printf '%s\n' "$out" | sed -n '1,4p'
	printf '%s\n' "$out" | grep -E '^(127\.0\.0\.1|::1) '
	echo "## rc=$rc"
}

emit() {
	rn inet
	rn inet6
	echo "## -rn -f bogus"
	"$N" -rn -f bogus 2>&1
	echo "## rc=$?"
}

if [ "$mode" = gen ]; then
	emit
	exit 0
fi

G=${B78_GOLDEN:-}
if [ -z "$G" ]; then
	for c in /usr/local/share/B78/B78-golden.txt "$(dirname "$0")/B78-golden.txt"; do
		if [ -f "$c" ]; then G=$c; break; fi
	done
fi
if [ -z "$G" ] || [ ! -f "$G" ]; then
	echo "B78-PROBE FAIL: golden not found" >&2
	exit 1
fi

T=${TMPDIR:-/tmp}/B78-probe.$$
mkdir -p "$T" || exit 1
trap 'rm -rf "$T"' EXIT

emit > "$T/out.txt"
n=$(grep -c '^## rc=' "$T/out.txt")
if diff -u "$G" "$T/out.txt" > "$T/diff.txt"; then
	echo "B78-GATE PASS $n/$n"
else
	echo "B78-GATE FAIL (see diff)"
	sed -n '1,80p' "$T/diff.txt"
	exit 1
fi
