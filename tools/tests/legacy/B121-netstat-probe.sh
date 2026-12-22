#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# B121 netstat probe: the remaining option corners that need no live
# table: -S and -q without an interface, -q with an unknown interface,
# -w with a non-numeric interval (digits collapsed like B120), and the
# -A Flowhash column header only (rows are live sockets).
set -u
LC_ALL=C
export LC_ALL
N=${NETSTAT:-/usr/sbin/netstat}
mode=${1:-check}

T=$(mktemp -d "${TMPDIR:-/tmp}/b121ns.XXXXXX")
trap 'rm -rf "$T"' EXIT

txt() { sed -e 's/[[:space:]]*$//' -e '/^$/d'; }

ndig() { sed -e 's/[0-9]/N/g' -e 's/NN*/N/g' -e 's/  */ /g' -e 's/^ //' -e 's/ $//'; }

run() {
	echo "## netstat $*"
	"$N" "$@" >"$T/o" 2>"$T/e" </dev/null
	echo "rc=$?"
	echo "[stdout]"
	txt <"$T/o" | sed "s|^$N:|netstat:|" | ndig
	echo "[stderr]"
	txt <"$T/e" | sed "s|^$N:|netstat:|" | ndig
}

runhdr() { # headers only: live rows vary with the machine
	echo "## netstat $*"
	"$N" "$@" >"$T/o" 2>"$T/e" </dev/null
	echo "rc=$?"
	echo "[stdout]"
	txt <"$T/o" | sed -n '/^Active Internet/p;/^Socket /p;/^Proto /p'
	echo "[stderr]"
	txt <"$T/e" | sed "s|^$N:|netstat:|"
}

emit() {
	run -S
	run -q
	run -q -I bogus
	run -w abc -I lo0 -n
	runhdr -A -n -l
}

if [ "$mode" = gen ]; then
	emit
	exit 0
fi

G=${B121_NETSTAT_GOLDEN:-}
if [ -z "$G" ]; then
	for c in /usr/local/share/B121/B121-netstat-golden.txt \
	    "$(dirname "$0")/B121-netstat-golden.txt"; do
		if [ -f "$c" ]; then G=$c; break; fi
	done
fi
[ -n "$G" ] || { echo "B121-NETSTAT-GATE FAIL no golden" >&2; exit 1; }

emit >"$T/out" 2>&1
if diff -u "$G" "$T/out" >"$T/diff" 2>&1; then
	echo "B121-NETSTAT-GATE PASS"
else
	echo "B121-NETSTAT-GATE FAIL (see diff)"
	head -80 "$T/diff"
	exit 1
fi
