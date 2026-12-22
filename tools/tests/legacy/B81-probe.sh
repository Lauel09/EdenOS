#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# B81 probe - netstat -i interface report vs the macOS host golden.
#   host: NETSTAT=/usr/sbin/netstat sh B81-probe.sh gen > B81-golden.txt
#   guest gate: B81-probe.sh  (NETSTAT defaults to /usr/sbin/netstat)
#
# The interface set and the packet counters are runtime data, so only the
# header and the lo0 rows are pinned: the first 47 columns (name, mtu,
# network, address) byte-exact, the counter columns normalized to N / -.
# The fe80::1 row is excluded: ravynOS's in6_ifattach_loopback configures
# only ::1 on lo0, while the host lo0 also carries a link-local address.
# See Docs/compat/B81.md.
set -u
N=${NETSTAT:-/usr/sbin/netstat}
mode=${1:-check}

norm() {
	awk '
	/^Name / { print; next }
	/^lo0 / {
		if ($0 ~ /fe80/) next
		p = substr($0, 1, 47)
		t = substr($0, 48)
		gsub(/[0-9]+/, "N", t)
		gsub(/ +/, " ", t)
		sub(/^ /, "", t)
		sub(/ $/, "", t)
		print p "| " t
		next
	}
	{ print }
	'
}

run() {
	echo "## netstat $*"
	out=$("$N" "$@" 2>&1)
	rc=$?
	printf '%s\n' "$out" | norm
	echo "## rc=$rc"
}

emit() {
	run -in -I lo0
	run -ibn -I lo0
	run -idn -I lo0
	run -itn -I lo0
	run -i -I bogus
	run -i -f bogus
}

if [ "$mode" = gen ]; then
	emit
	exit 0
fi

G=${B81_GOLDEN:-}
if [ -z "$G" ]; then
	for c in /usr/local/share/B81/B81-golden.txt "$(dirname "$0")/B81-golden.txt"; do
		if [ -f "$c" ]; then G=$c; break; fi
	done
fi
if [ -z "$G" ] || [ ! -f "$G" ]; then
	echo "B81-PROBE FAIL: golden not found" >&2
	exit 1
fi

T=${TMPDIR:-/tmp}/B81-probe.$$
mkdir -p "$T" || exit 1
trap 'rm -rf "$T"' EXIT

emit > "$T/out.txt"
n=$(grep -c '^## rc=' "$T/out.txt")
if diff -u "$G" "$T/out.txt" > "$T/diff.txt"; then
	echo "B81-GATE PASS $n/$n"
else
	echo "B81-GATE FAIL (see diff)"
	sed -n '1,80p' "$T/diff.txt"
	exit 1
fi
