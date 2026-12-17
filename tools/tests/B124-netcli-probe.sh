#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# B124 networking CLI probe: argument-error and display shapes for the
# next slice of the differential corpus. Usage:
#   B124-netcli-probe.sh <family> [gen|check]
# Families: netstat route ifconfig host arp ndp ping6 nc. The host macOS
# tool is the reference; live tables, root-only and network answers are
# not pinned (Docs/compat networking CLI notes).
set -u
LC_ALL=C
export LC_ALL
fam=${1:?family}
mode=${2:-check}

T=$(mktemp -d "${TMPDIR:-/tmp}/b124.XXXXXX")
trap 'rm -rf "$T"' EXIT

TO=
if command -v timeout >/dev/null 2>&1; then TO="timeout 20"; fi

norm() { # $1 = binary path as invoked
	sed -E \
	    -e "s|^$1: |$(basename "$1"): |" \
	    -e 's/time=[0-9.]+ ms/time=T ms/' \
	    -e 's/round-trip min\/avg\/max\/std-dev = .*/round-trip min\/avg\/max\/std-dev = M/' \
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
		for o in -f -p -I -T -M -q -w; do run "$N" "$o"; done
		;;
	route)
		R=${ROUTE:-/sbin/route}
		run "$R" monitor foo
		run "$R" monitor -inet
		run "$R" -n monitor -inet6
		run "$R" monitor -inet foo
		run "$R" monitor foo bar
		run "$R" -q monitor foo
		;;
	ifconfig)
		I=${IFCONFIG:-/usr/sbin/ifconfig}
		run "$I" lo0 inet
		run "$I" lo0 inet6
		run "$I" lo0 link
		run "$I" lo0 ether
		;;
	host)
		H=${HOST:-/usr/bin/host}
		run "$H" -t 12345 localhost
		run "$H" -t 65536 localhost
		run "$H" -t -1 localhost
		run "$H" -c abc localhost
		run "$H" -c 12345 localhost
		run "$H" -V extra
		;;
	arp)
		A=${ARP:-/usr/sbin/arp}
		run "$A" -a 127.0.0.1
		run "$A" -i lo0 -n 127.0.0.1
		;;
	ndp)
		D=${NDP:-/usr/sbin/ndp}
		run "$D" -d ::1 extra
		run "$D" -f /dev/null extra
		run "$D" -W 1 2
		;;
	ping6)
		P6=${PING6:-/sbin/ping6}
		run "$P6" -P 1 -c 1 ::1
		run "$P6" -K 300 -c 1 ::1
		run "$P6" -z 256 -c 1 ::1
		run "$P6" -z abc -c 1 ::1
		;;
	nc)
		NCB=${NC:-/usr/bin/nc}
		run "$NCB" -k 127.0.0.1 1
		run "$NCB" -p 1234 -l 0
		run "$NCB" -p abc 127.0.0.1 1
		run "$NCB" -p 70000 127.0.0.1 1
		;;
	*)
		echo "B124: unknown family $fam" >&2
		exit 2
		;;
	esac
}

if [ "$mode" = gen ]; then
	emit
	exit 0
fi

G=${B124_GOLDEN:-}
if [ -z "$G" ]; then
	for c in "/usr/local/share/B124/B124-$fam-golden.txt" \
	    "$(dirname "$0")/B124-$fam-golden.txt"; do
		if [ -f "$c" ]; then G=$c; break; fi
	done
fi
GATE=$(echo "B124-$fam-GATE" | tr 'a-z' 'A-Z')
[ -n "$G" ] || { echo "$GATE FAIL no golden" >&2; exit 1; }

emit >"$T/out" 2>&1
if diff -u "$G" "$T/out" >"$T/diff" 2>&1; then
	echo "$GATE PASS"
else
	echo "$GATE FAIL (see diff)"
	head -80 "$T/diff"
	exit 1
fi
