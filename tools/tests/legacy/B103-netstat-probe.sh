#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -u
N=${NETSTAT:-/usr/sbin/netstat}
H=${B103_HOLD:-/usr/local/bin/B103-hold}
mode=${1:-check}

T=$(mktemp -d "${TMPDIR:-/tmp}/b103.XXXXXX")
SOCK=$T/sock
HPID=
cleanup() {
	[ -n "$HPID" ] && kill "$HPID" 2>/dev/null
	rm -rf "$T"
}
trap cleanup EXIT INT TERM

"$H" "$SOCK" >"$T/hold.err" 2>&1 &
HPID=$!
i=0
while [ ! -f "$SOCK.ready" ] && [ $i -lt 100 ]; do
	sleep 0.1
	i=$((i + 1))
done
if [ ! -f "$SOCK.ready" ]; then
	echo "B103-NETSTAT-GATE FAIL holder did not start"
	cat "$T/hold.err" >&2
	exit 1
fi

det() {
	echo "## netstat $*"
	out=$("$N" "$@" 2>&1)
	rc=$?
	printf '%s\n' "$out" | sed "s|^[^ ]*netstat:|netstat:|"
	echo "## rc=$rc"
}

eph() {
	awk -v fixed="27991 27992 27993 27994" '
	function ephaddr(a,   n, suf, out, j) {
		n = split(a, p, ".")
		if (n < 2) return a
		suf = p[n]
		if (suf !~ /^[0-9]+$/) return a
		if ((" " fixed " ") ~ (" " suf " ")) return a
		p[n] = "EPH"
		out = p[1]
		for (j = 2; j <= n; j++) out = out "." p[j]
		return out
	}
	{
		line = ""
		for (i = 1; i <= NF; i++) {
			f = $i
			if (i >= 4 && i <= 5) f = ephaddr(f)
			line = line (i > 1 ? " " : "") f
		}
		print line
	}'
}

vcanon() {
	awk -v fixed="27991 27992 27993 27994" '
	function ephaddr(a,   n, suf, out, j) {
		n = split(a, p, ".")
		if (n < 2) return a
		suf = p[n]
		if (suf !~ /^[0-9]+$/) return a
		if ((" " fixed " ") ~ (" " suf " ")) return a
		p[n] = "EPH"
		out = p[1]
		for (j = 2; j <= n; j++) out = out "." p[j]
		return out
	}
	{
		pi = 0
		for (i = 1; i <= NF; i++)
			if ($i ~ /^[^.:][^:]*:[0-9]+$/ && pi == 0) pi = i
		line = ""
		for (i = 1; i <= NF; i++) {
			f = $i
			if (i >= 4 && i <= 5) f = ephaddr(f)
			if (pi > 0) {
				if (i == pi) f = "PROC:PID"
				else if (i == pi - 2 || i == pi - 1) f = "N"
				else if (i > pi && i <= pi + 5) f = "H"
				else if (i == pi + 6 || i == pi + 7) f = "N"
				else if (i == pi + 8) f = "H"
			}
			line = line (i > 1 ? " " : "") f
		}
		print line
	}'
}

acanon() {
	awk -v fixed="27991 27992 27993 27994" '
	function ephaddr(a,   n, suf, out, j) {
		n = split(a, p, ".")
		if (n < 2) return a
		suf = p[n]
		if (suf !~ /^[0-9]+$/) return a
		if ((" " fixed " ") ~ (" " suf " ")) return a
		p[n] = "EPH"
		out = p[1]
		for (j = 2; j <= n; j++) out = out "." p[j]
		return out
	}
	{
		line = ""
		for (i = 1; i <= NF; i++) {
			f = $i
			if (i == 1) f = "PTR"
			else if (i == 2) f = "HASH"
			else if (i >= 6 && i <= 7) f = ephaddr(f)
			line = line (i > 1 ? " " : "") f
		}
		print line
	}'
}

ucanon() {
	awk -v sock="$SOCK" '
	{
		gsub(sock, "SOCK")
		pi = 0
		for (i = 1; i <= NF; i++)
			if ($i ~ /^[^.:][^:]*:[0-9]+$/ && pi == 0) pi = i
		line = ""
		for (i = 1; i <= NF; i++) {
			f = $i
			if (i == 1 || i == 5 || i == 6 || i == 8) f = "PTR"
			if (pi > 0) {
				if (i == pi) f = "PROC:PID"
				else if (i == pi - 2 || i == pi - 1) f = "N"
				else if (i > pi && i < NF) {
					o = i - pi
					if (o <= 5 || o == 8) f = "H"
					else if (o == 6 || o == 7) f = "N"
				}
			}
			line = line (i > 1 ? " " : "") f
		}
		print line
	}'
}

live() {
	echo "## netstat $*"
	"$N" "$@" >"$T/cap" 2>"$T/err"
	rc=$?
	head -2 "$T/cap"
	case " $* " in
	*" -vn "*|*" -v "*)
		grep -E '2799[1-4]' "$T/cap" | grep -v TIME_WAIT | vcanon | LC_ALL=C sort ;;
	*" -An "*|*" -A "*)
		grep -E '2799[1-4]' "$T/cap" | grep -v TIME_WAIT | acanon | LC_ALL=C sort ;;
	*)
		grep -E '2799[1-4]' "$T/cap" | grep -v TIME_WAIT | eph | LC_ALL=C sort ;;
	esac
	sed "s|^[^ ]*netstat:|netstat:|" "$T/err"
	echo "## rc=$rc"
}

unixlive() {
	echo "## netstat $*"
	"$N" "$@" >"$T/cap" 2>"$T/err"
	rc=$?
	head -2 "$T/cap"
	grep -F "$SOCK" "$T/cap" | ucanon | LC_ALL=C sort
	sed "s|^[^ ]*netstat:|netstat:|" "$T/err"
	echo "## rc=$rc"
}

defsec() {
	echo "## netstat $* (unix section)"
	"$N" "$@" 2>/dev/null | awk '/^Active LOCAL/{p=1} p{print} p&&++n==2{exit}'
}

emit() {
	det -Z
	det -h
	det -M
	det -p
	det -f
	det -f bogus
	det -p bogus
	det -p rawip
	det -q
	det -q -an
	det -S
	det -I lo0 -q
	live -an
	live -n
	live -a
	live -l
	live -xan
	live -an -p tcp
	live -an -p udp
	live -an -f inet
	live -an -f inet6
	live -An
	live -vn
	live -v
	live -tn
	det -an -p icmp
	det -an -p ipsec
	det -an -p ip
	det -an -p igmp
	unixlive -an -f unix
	unixlive -vn -f unix
	unixlive -un
	defsec -an
}

emit >"$T/emit"
if [ "$mode" = gen ]; then
	cat "$T/emit"
	exit 0
fi

G=${B103_NETSTAT_GOLDEN:-}
if [ -z "$G" ]; then
	for c in /usr/local/share/B103/B103-netstat-golden.txt \
	    "$(dirname "$0")/B103-netstat-golden.txt"; do
		if [ -f "$c" ]; then G=$c; break; fi
	done
fi
[ -n "$G" ] || { echo "B103-NETSTAT-GATE FAIL no golden" >&2; exit 1; }

if diff -u "$G" "$T/emit" >"$T/diff" 2>&1; then
	echo "B103-NETSTAT-GATE PASS"
else
	echo "B103-NETSTAT-GATE FAIL (see diff)"
	head -250 "$T/diff"
	exit 1
fi
