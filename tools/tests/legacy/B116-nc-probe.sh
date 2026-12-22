#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# B116 probe: nc(1) address family (-4/-6), -n, UDP (-u), Unix sockets (-U),
# port ranges, -c CRLF, -z/-l conflict, listen address. Golden: two identical
# host runs of `gen`.
set -u
N=${NC:-/usr/bin/nc}
mode=${1:-check}
P1=28137
P2=28138
P3=28139
P4=28140
P5=28141
P6=28142
P7=28143
SVC=27999

T=$(mktemp -d "${TMPDIR:-/tmp}/b116.XXXXXX")
LPID=
cleanup() {
	[ -n "$LPID" ] && kill "$LPID" 2>/dev/null
	[ -n "$LPID" ] && wait "$LPID" 2>/dev/null
	rm -rf "$T"
}
trap cleanup EXIT INT TERM

start_once() {
	"$N" "$@" </dev/null >"$T/lout" 2>"$T/lerr" &
	LPID=$!
}

stop_once() {
	[ -n "$LPID" ] && kill "$LPID" 2>/dev/null
	[ -n "$LPID" ] && wait "$LPID" 2>/dev/null
	LPID=
}

cap() {
	echo "## nc $*"
	"$N" "$@" </dev/null >"$T/cout" 2>"$T/cerr"
	echo "rc=$?"
	echo "[stdout]"
	cat "$T/cout"
	echo "[stderr]"
	cat "$T/cerr"
}

# cap_open <listener args> -- <client args>: retries until the client
# succeeds because the one-shot listener may not be ready yet.
cap_open() {
	lis=$1
	shift
	i=0
	rc=1
	while [ $i -lt 100 ]; do
		start_once $lis
		"$N" "$@" </dev/null >"$T/cout" 2>"$T/cerr"
		rc=$?
		stop_once
		[ $rc -eq 0 ] && break
		sleep 0.05
		i=$((i + 1))
	done
	echo "## nc $* (listener: nc $lis)"
	echo "rc=$rc"
	echo "[stdout]"
	cat "$T/cout"
	echo "[stderr]"
	cat "$T/cerr"
}

emit() {
	echo "## -z with -l"
	cap -z -l "$P1"
	cap -u -z -l "$P1"

	echo "## tcp4 listener $P1"
	cap_open "-l $P1" -4 -z -v 127.0.0.1 "$P1"
	cap_open "-l $P1" -6 -z -v 127.0.0.1 "$P1"
	cap_open "-l $P1" -z -v 127.0.0.1 "$P1"
	cap -4 -z -v ::1 "$P1"

	echo "## tcp6 listener $P2"
	cap_open "-6 -l ::1 $P2" -6 -z -v ::1 "$P2"
	cap_open "-l ::1 $P2" -6 -z -v ::1 "$P2"
	cap -4 -z -v ::1 "$P2"
	cap -4 -6 -z -v ::1 "$P2"
	cap -6 -4 -z -v ::1 "$P2"

	echo "## -n"
	cap -n -z -v localhost "$P3"
	cap_open "-l $P3" -4 -z -v localhost "$P3"

	echo "## port ranges"
	cap_open "-l $P4" -z -v 127.0.0.1 "$P4-$((P4 + 2))"
	cap_open "-l $P4" -z 127.0.0.1 "$P4-$((P4 + 2))"
	cap -z -v 127.0.0.1 "$((P4 + 1))-$((P4 + 2))"
	cap -z 127.0.0.1 "$((P4 + 1))-$((P4 + 2))"
	cap -z 127.0.0.1 "$P4-"
	cap -z 127.0.0.1 "$((P4 + 2))-$P4"
	cap -z 127.0.0.1 0-5

	echo "## service name $SVC"
	cap_open "-l $SVC" -z -v 127.0.0.1 "$SVC"

	echo "## udp"
	cap -u -z -v 127.0.0.1 "$P5"
	cap -u -z 127.0.0.1 "$P5"
	cap -u -z -v 127.0.0.1 "$P5-$((P5 + 1))"
	cap -u -z 127.0.0.1 70000

	echo "## unix"
	rm -f "$T/us"
	i=0
	urc=1
	while [ $i -lt 100 ]; do
		start_once -U -l "$T/us"
		j=0
		while [ ! -S "$T/us" ] && [ $j -lt 100 ]; do
			sleep 0.01
			j=$((j + 1))
		done
		printf 'unix\n' | "$N" -U "$T/us" >"$T/ucout" 2>"$T/ucerr"
		urc=$?
		j=0
		while ! grep -qx unix "$T/lout" 2>/dev/null && [ $j -lt 300 ]; do
			sleep 0.01
			j=$((j + 1))
		done
		stop_once
		[ $urc -eq 0 ] && grep -qx unix "$T/lout" && break
		i=$((i + 1))
	done
	echo "## nc -U -l then nc -U"
	echo "rc=$urc"
	echo "[recv]"
	cat "$T/lout"
	echo "[stderr]"
	cat "$T/ucerr"
	rm -f "$T/us"

	echo "## -c crlf"
	start_once -l -k "$P6"
	i=0
	until "$N" -z 127.0.0.1 "$P6" >/dev/null 2>&1; do
		i=$((i + 1))
		[ $i -lt 100 ] || break
	done
	printf 'a\nb\n' | "$N" -c 127.0.0.1 "$P6" >/dev/null 2>&1
	i=0
	while [ "$(wc -c < "$T/lout")" -lt 5 ] && [ $i -lt 100 ]; do
		sleep 0.01
		i=$((i + 1))
	done
	stop_once
	echo "## -c sender input a-NL b-NL"
	echo "[recv]"
	od -An -c "$T/lout"

	echo "## listen address ::1"
	cap_open "-l ::1 $P7" -6 -z -v ::1 "$P7"
}

if [ "$mode" = gen ]; then
	emit
	exit 0
fi

G=${B116_NC_GOLDEN:-}
if [ -z "$G" ]; then
	for c in /usr/local/share/B116/B116-nc-golden.txt \
	    "$(dirname "$0")/B116-nc-golden.txt"; do
		if [ -f "$c" ]; then
			G=$c
			break
		fi
	done
fi
[ -n "$G" ] || { echo "B116-NC-GATE FAIL no golden" >&2; exit 1; }

emit >"$T/out" 2>&1
if diff -u "$G" "$T/out" >"$T/diff" 2>&1; then
	echo "B116-NC-GATE PASS"
	exit 0
fi
echo "B116-NC-GATE FAIL"
head -60 "$T/diff"
exit 1
