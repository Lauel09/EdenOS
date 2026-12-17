#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# B125 networking CLI probe: next slice of argument/display shapes.
# Usage: B125-netcli-probe.sh <family> [gen|check]
# Families: netstat route ifconfig host arp ping ping6 nc traceroute.
# The host macOS tool is the reference; live tables, root-only and network
# answers are not pinned (Docs/compat networking CLI notes).
set -u
LC_ALL=C
export LC_ALL
fam=${1:?family}
mode=${2:-check}

T=$(mktemp -d "${TMPDIR:-/tmp}/b125.XXXXXX")
trap 'rm -rf "$T"' EXIT

TO=
if command -v timeout >/dev/null 2>&1; then TO="timeout 20"; fi

norm() { # $1 = binary path as invoked
	sed -E \
	    -e "s|^$1: |$(basename "$1"): |" \
	    -e 's/time=[0-9.]+ ms/time=T ms/' \
	    -e 's/round-trip min\/avg\/max\/std-dev = .*/round-trip min\/avg\/max\/std-dev = M/' \
	    -e 's/round-trip min\/avg\/max\/stddev = .*/round-trip min\/avg\/max\/stddev = M/' \
	    -e 's/[[:space:]]+$//' -e '/^$/d'
}

run() { # $1 = binary, rest = args
	b=$1; shift
	echo "## $(basename "$b") $*"
	$TO "$b" "$@" >"$T/o" 2>"$T/e" </dev/null
	echo "rc=$?"
	echo "[stdout]"
	norm "$b" <"$T/o"
	echo "[stderr]"
	norm "$b" <"$T/e"
}

emit() {
	case $fam in
	netstat)
		N=${NETSTAT:-/usr/sbin/netstat}
		run "$N" -N /nonexistent
		;;
	route)
		R=${ROUTE:-/sbin/route}
		run "$R" get
		run "$R" -Z
		run "$R" -n show -f bogus
		;;
	ifconfig)
		I=${IFCONFIG:-/usr/sbin/ifconfig}
		run "$I" -m lo0
		;;
	host)
		H=${HOST:-/usr/bin/host}
		run "$H" -c 0 localhost
		run "$H" -t 0 localhost
		;;
	arp)
		A=${ARP:-/usr/sbin/arp}
		run "$A" -n 127.0.0.1
		run "$A" -i lo0 -x -l
		run "$A" -x -n 127.0.0.1
		run "$A" -i bogus -n 127.0.0.1
		;;
	ping)
		P=${PING:-/sbin/ping}
		run "$P" -c 1 127.1
		run "$P" -c 1 0x7f.0.0.1
		run "$P" -c 1 -S 127.0.0.1 127.0.0.1
		run "$P" -c 1 -I 127.0.0.1 127.0.0.1
		run "$P" -c 1 -h 1 127.0.0.1
		run "$P" -c 1 -G 1 127.0.0.1
		run "$P" -c 1 -G 8 -h 4 127.0.0.1
		run "$P" -c 1 -G 1 -g 1 127.0.0.1
		run "$P" -c 1 -g 127.0.0.1 127.0.0.1
		run "$P" -c 1 -s 0 -p 0102 127.0.0.1
		;;
	ping6)
		P6=${PING6:-/sbin/ping6}
		run "$P6" -c 1 -h 1 ::1
		run "$P6" -c 1 -N 1 ::1
		;;
	nc)
		NCB=${NC:-/usr/bin/nc}
		run "$NCB" -d 127.0.0.1 1
		run "$NCB" -vv -z 127.0.0.1 1
		run "$NCB" -u -z -v 127.0.0.1 1
		;;
	traceroute)
		TR=${TRACEROUTE:-/usr/sbin/traceroute}
		run "$TR" -z abc 127.0.0.1
		run "$TR" -Q abc 127.0.0.1
		run "$TR" -M bogus 127.0.0.1
		run "$TR" -a abc 127.0.0.1
		run "$TR" -g abc 127.0.0.1
		run "$TR" -P 999 127.0.0.1
		run "$TR" -t 999 127.0.0.1
		;;
	*)
		echo "B125: unknown family $fam" >&2
		exit 2
		;;
	esac
}

if [ "$mode" = gen ]; then
	emit
	exit 0
fi

G=${B125_GOLDEN:-}
if [ -z "$G" ]; then
	for c in "/usr/local/share/B125/B125-$fam-golden.txt" \
	    "$(dirname "$0")/B125-$fam-golden.txt"; do
		if [ -f "$c" ]; then G=$c; break; fi
	done
fi
GATE=$(echo "B125-$fam-GATE" | tr 'a-z' 'A-Z')
[ -n "$G" ] || { echo "$GATE FAIL no golden" >&2; exit 1; }

emit >"$T/out" 2>&1
if diff -u "$G" "$T/out" >"$T/diff" 2>&1; then
	echo "$GATE PASS"
else
	echo "$GATE FAIL (see diff)"
	head -80 "$T/diff"
	exit 1
fi
