#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# B118 arp/ndp probe: option and error matrix (usage, getopt diagnostics,
# missing operands, empty loopback table, no-entry and unknown-host texts)
# diffed exactly against the macOS host golden. No live neighbor entry or
# expire timer is pinned; -a/-l table shapes are B95's.
set -u
A=${ARP:-/usr/sbin/arp}
D=${NDP:-/usr/sbin/ndp}
mode=${1:-check}

T=$(mktemp -d "${TMPDIR:-/tmp}/b118nbr.XXXXXX")
trap 'rm -rf "$T"' EXIT

txt() { sed -e 's/[[:space:]]*$//' -e '/^$/d'; }

run() { # $1 = bin, rest = args
	b=$1; shift
	echo "## $(basename "$b") $*"
	"$b" "$@" >"$T/o" 2>"$T/e"
	echo "rc=$?"
	echo "[stdout]"
	txt <"$T/o" | sed "s|^$b:|$(basename "$b"):|"
	echo "[stderr]"
	txt <"$T/e" | sed "s|^$b:|$(basename "$b"):|"
}

emit() {
	run "$A"
	run "$A" -Z
	run "$A" -s
	run "$A" -s 1.2.3.4
	run "$A" -d
	run "$A" -i
	run "$A" -f
	run "$A" -n -a -i lo0
	run "$A" -n -i lo0 127.0.0.1
	run "$A" -n 192.0.2.1
	run "$A" -n nosuch.invalid
	run "$A" -l -i lo0
	run "$D"
	run "$D" -Z
	run "$D" -d
	run "$D" -s
	run "$D" -i
	run "$D" -f
	run "$D" -n 2001:db8::1
	run "$D" -n nosuch.invalid
}

if [ "$mode" = gen ]; then
	emit
	exit 0
fi

G=${B118_NBR_GOLDEN:-}
if [ -z "$G" ]; then
	for c in /usr/local/share/B118/B118-nbr-golden.txt \
	    "$(dirname "$0")/B118-nbr-golden.txt"; do
		if [ -f "$c" ]; then G=$c; break; fi
	done
fi
[ -n "$G" ] || { echo "B118-NBR-GATE FAIL no golden" >&2; exit 1; }

emit >"$T/out" 2>&1
if diff -u "$G" "$T/out" >"$T/diff" 2>&1; then
	echo "B118-NBR-GATE PASS"
else
	echo "B118-NBR-GATE FAIL (see diff)"
	head -60 "$T/diff"
	exit 1
fi
