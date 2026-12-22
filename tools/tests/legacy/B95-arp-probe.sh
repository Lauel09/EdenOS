#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# B95 arp probe: deterministic arp(8) output diffed exactly against the host
# golden; -a/-l/-x live tables format-validated (entries and expire timers are
# machine-specific; exact -a/-la parity with the host binary is checked by
# B95-arp-build.sh).  Always invoked as /usr/sbin/arp so getopt diagnostics
# match the host byte for byte.
set -u
A=${ARP:-/usr/sbin/arp}
mode=${1:-check}

T=$(mktemp -d "${TMPDIR:-/tmp}/b95arp.XXXXXX")
trap 'rm -rf "$T"' EXIT
IFNAMES=$(ifconfig -l 2>/dev/null)

norm() {
	sed "s|^$A:|arp:|"
}

run() {
	echo "## arp $*"
	"$A" "$@" > "$T/r.out" 2>&1
	rc=$?
	norm < "$T/r.out"
	echo "## rc=$rc"
}

# same, but bounded: -d waits on a routing-socket reply
runb() {
	echo "## arp $*"
	"$A" "$@" > "$T/b.out" 2>&1 &
	p=$!
	( sleep 10; kill "$p" 2>/dev/null ) & w=$!
	wait "$p"; rc=$?
	kill "$w" 2>/dev/null
	wait "$w" 2>/dev/null
	norm < "$T/b.out"
	echo "## rc=$rc"
}

# arp [-n] -a: one row per cached neighbor
checka() {
	echo "## arp $*"
	"$A" "$@" > "$T/a.out" 2>&1
	rc=$?
	awk '
	function bad() { errs++; print "BAD " $0 }
	$0 ~ /^\? \([0-9]+\.[0-9]+\.[0-9]+\.[0-9]+\) at / {
		rest = $0
		sub(/^\? \([0-9]+\.[0-9]+\.[0-9]+\.[0-9]+\) at /, "", rest)
		if (rest !~ /^([0-9a-f]+(:[0-9a-f]+)*|\(incomplete\)) on [A-Za-z0-9]+( ifscope)?( permanent)?( published( \(proxy only\))?)?( \[[a-z0-9]+\])?$/)
			bad()
		rows++
		next
	}
	{ bad() }
	END { print (errs ? "ROWS bad " errs : "ROWS ok") }' "$T/a.out"
	echo "## rc=$rc"
}

# arp -l -a: fixed-width extended neighbor table
checkl() {
	echo "## arp $*"
	"$A" "$@" > "$T/l.out" 2>&1
	rc=$?
	awk -v known="$IFNAMES" '
	function bad() { errs++; print "BAD " $0 }
	function expire(v) {
		sub(/ +$/, "", v)
		return v == "(none)" || v == "expired" || \
		    v ~ /^[0-9]+[dhms]([0-9]+[dhms])*$/
	}
	NR == 1 {
		h = "Neighbor                Linklayer Address Expire(O) Expire(I)          Netif Refs Prbs"
		if ($0 != h && $0 != h " RSSI    LQM     NPM    ")
			bad()
		next
	}
	{
		if (length($0) < 70) { bad(); next }
		ll = substr($0, 25, 17); sub(/ +$/, "", ll)
		if (ll != "(incomplete)" && ll !~ /^[0-9a-f]+(:[0-9a-f]+)*$/) bad()
		if (!expire(substr($0, 43, 9)) || !expire(substr($0, 53, 9))) bad()
		if (substr($0, 24, 1) != " " || substr($0, 42, 1) != " " || \
		    substr($0, 52, 1) != " " || substr($0, 62, 1) != " ") bad()
		ifn = substr($0, 63, 8); sub(/^ +/, "", ifn)
		if (ifn == "" || index(" " known " ", " " ifn " ") == 0) bad()
		tail = substr($0, 71)
		if (tail != "" && tail !~ /^ +[0-9]+( +[0-9]+)?( none)?( +(unknown|-?[0-9]+))?( +(off|unknown|poor|good)| +-?[0-9]+)?( +(unknown|near|general|far)| +-?[0-9]+)? *$/)
			bad()
		rows++
	}
	END { print (errs ? "ROWS bad " errs : "ROWS ok") }' "$T/l.out"
	echo "## rc=$rc"
}

emit() {
	checka -n -a
	checkl -n -l -a
	checkl -n -x -l -a
	run -f /nonexistent
	run -i bogus0 -a
	run -a extra
	run -q
	run -s 1.2.3.4 zz:zz
	runb -d 10.99.99.99
	run -n 10.99.99.99
}

if [ "$mode" = gen ]; then
	emit
	exit 0
fi

G=${B95_ARP_GOLDEN:-}
if [ -z "$G" ]; then
	for c in /usr/local/share/B95/B95-arp-golden.txt \
	    "$(dirname "$0")/B95-arp-golden.txt"; do
		if [ -f "$c" ]; then G=$c; break; fi
	done
fi
[ -n "$G" ] || { echo "B95-ARP-GATE FAIL no golden" >&2; exit 1; }

emit > "$T/out" 2>&1
if diff -u "$G" "$T/out" > "$T/diff" 2>&1; then
	echo "B95-ARP-GATE PASS"
else
	echo "B95-ARP-GATE FAIL (see diff)"
	head -40 "$T/diff"
	exit 1
fi
