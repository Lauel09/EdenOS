#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -u
N=${NDP:-/usr/sbin/ndp}
mode=${1:-check}

T=$(mktemp -d "${TMPDIR:-/tmp}/b95ndp.XXXXXX")
trap 'rm -rf "$T"' EXIT
IFNAMES=$(ifconfig -l 2>/dev/null)

norm() {
	sed "s|^$N:|ndp:|"
}

run() {
	echo "## ndp $*"
	"$N" "$@" > "$T/r.out" 2>&1
	rc=$?
	norm < "$T/r.out"
	echo "## rc=$rc"
}

runk() {
	echo "## ndp $*"
	"$N" "$@" > "$T/k.out" 2>&1
	rc=$?
	awk '
	/^(set: cannot configure a new entry|delete: cannot delete non-NDP entry|writing to routing socket: .*|[0-9a-f:]*: No such process)$/ {
		if (!k) print "KROUTE"
		k = 1
		next
	}
	{ print }' "$T/k.out"
	echo "## rc=$rc"
}

checkn() {
	echo "## ndp $*"
	"$N" "$@" > "$T/n.out" 2>&1
	rc=$?
	awk -v known="$IFNAMES" '
	function bad() { errs++; print "BAD " $0 }
	function expire(v) { return v == "permanent" || v == "expired" || \
	    v ~ /^[0-9]+[dhms]([0-9]+[dhms])*$/ }
	function lladdr(v) { return v == "(incomplete)" || \
	    v ~ /^[0-9a-f]+(:[0-9a-f]+)*$/ }
	NR == 1 {
		if ($0 != "Neighbor                                Linklayer Address  Netif Expire    St Flgs Prbs")
			bad()
		next
	}
	{
		if (!lladdr($2)) bad()
		if (index(" " known " ", " " $3 " ") == 0) bad()
		if (!expire($4)) bad()
		if ($5 !~ /^[A-Za-z]$/) bad()
		rows++
	}
	END { print (errs ? "ROWS bad " errs : "ROWS ok") }' "$T/n.out"
	echo "## rc=$rc"
}

checkl() {
	echo "## ndp $*"
	"$N" "$@" > "$T/l.out" 2>&1
	rc=$?
	awk -v known="$IFNAMES" '
	function bad() { errs++; print "BAD " $0 }
	function expire(v) { return v == "(none)" || v == "expired" || \
	    v ~ /^[0-9]+[dhms]([0-9]+[dhms])*$/ }
	function lladdr(v) { return v == "(incomplete)" || \
	    v ~ /^[0-9a-f]+(:[0-9a-f]+)*$/ }
	NR == 1 {
		if ($0 !~ /^Neighbor +Linklayer Address +Netif +Expire\(O\) +Expire\(I\) +St +Flgs +Prbs/)
			bad()
		next
	}
	{
		if (!lladdr($2)) bad()
		if (index(" " known " ", " " $3 " ") == 0) bad()
		if (!expire($4) || !expire($5)) bad()
		if ($6 !~ /^[A-Za-z]$/) bad()
		rows++
	}
	END { print (errs ? "ROWS bad " errs : "ROWS ok") }' "$T/l.out"
	echo "## rc=$rc"
}

checki() {
	echo "## ndp $*"
	"$N" "$@" > "$T/i.out" 2>&1
	rc=$?
	awk '
	function bad() { errs++; print "BAD " $0 }
	NR == 1 {
		if ($0 !~ /^linkmtu=[0-9]+, curhlim=[0-9]+, basereachable=[0-9]+s[0-9]+ms, reachable=[0-9]+s, retrans=[0-9]+s[0-9]+ms$/)
			bad()
		next
	}
	$0 ~ /^Flags: 0x[0-9a-f]+( [A-Z_]+)* $/ { next }
	{ bad() }
	END { print (errs ? "INFO bad " errs : "INFO ok") }' "$T/i.out"
	echo "## rc=$rc"
}

checkp() {
	echo "## ndp $*"
	"$N" "$@" > "$T/p.out" 2>&1
	rc=$?
	awk '
	function bad() { errs++; print "BAD " $0 }
	$0 ~ /^[0-9a-f:]+(%[A-Za-z0-9]+)?\/[0-9]+ if=[A-Za-z0-9]+$/ { next }
	$0 ~ /^flags=[A-Z]+ vltime=([0-9]+|infinity), pltime=([0-9]+|infinity), expire=(Never|[0-9]+[dhms][0-9dhms]*), ref=[0-9]+$/ { next }
	$0 == "  No advertising router" { next }
	$0 == "  advertised by" { next }
	$0 ~ /^    [0-9a-f:]+(%[A-Za-z0-9]+)? \([a-z]+\)$/ { next }
	{ bad() }
	END { print (errs ? "PLIST bad " errs : "PLIST ok") }' "$T/p.out"
	echo "## rc=$rc"
}

checkr() {
	echo "## ndp $*"
	"$N" "$@" > "$T/rt.out" 2>&1
	rc=$?
	awk '
	function bad() { errs++; print "BAD " $0 }
	$0 !~ /^[0-9a-f:]+(%[A-Za-z0-9]+)? if=[A-Za-z0-9]+, flags=[A-Z]*, pref=(high|medium|low|rsv), expire=(Never|[0-9]+[dhms][0-9dhms]*)$/ { bad() }
	END { print (errs ? "RLIST bad " errs : "RLIST ok") }' "$T/rt.out"
	echo "## rc=$rc"
}

checkI() {
	echo "## ndp $*"
	"$N" "$@" > "$T/d.out" 2>&1
	rc=$?
	awk '
	function bad() { errs++; print "BAD " $0 }
	$0 !~ /^(ND default interface = [A-Za-z0-9]+|No default interface\.)$/ { bad() }
	END { print (errs ? "DEFIF bad " errs : "DEFIF ok") }' "$T/d.out"
	echo "## rc=$rc"
}

emit() {
	checkn -n -a
	checkl -n -l -a
	checkl -n -x -l -a
	checkp -p
	checkr -r
	checkI -I
	checki -i lo0
	run -f /nonexistent
	run -i bogus0 -a
	run -n 2001:db8::1
	runk -s 2001:db8::1 zz:zz
	runk -d 2001:db8::1
	run -q
	run -t
	run -u
	run -v
}

if [ "$mode" = gen ]; then
	emit
	exit 0
fi

G=${B95_NDP_GOLDEN:-}
if [ -z "$G" ]; then
	for c in /usr/local/share/B95/B95-ndp-golden.txt \
	    "$(dirname "$0")/B95-ndp-golden.txt"; do
		if [ -f "$c" ]; then G=$c; break; fi
	done
fi
[ -n "$G" ] || { echo "B95-NDP-GATE FAIL no golden" >&2; exit 1; }

emit > "$T/out" 2>&1
if diff -u "$G" "$T/out" > "$T/diff" 2>&1; then
	echo "B95-NDP-GATE PASS"
else
	echo "B95-NDP-GATE FAIL (see diff)"
	head -40 "$T/diff"
	exit 1
fi
