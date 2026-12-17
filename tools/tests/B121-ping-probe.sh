#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# B121 ping/ping6 probe: output and option shapes left unpinned by B118
# (getopt/usage), B119 (loopback shapes) and B120 (-n -v -p -S -i -D -M -k
# -G -g -T -I -b and the oversize send failure): the remaining flag
# combinations that need no network answer, and every numeric-value parse
# error. Timings and the audible bell are normalized.
set -u
LC_ALL=C
export LC_ALL
P=${PING:-/sbin/ping}
P6=${PING6:-/sbin/ping6}
mode=${1:-check}

T=$(mktemp -d "${TMPDIR:-/tmp}/b121ping.XXXXXX")
trap 'rm -rf "$T"' EXIT

TO=
if command -v timeout >/dev/null 2>&1; then TO="timeout 30"; fi

BELL=$(printf '\a')

norm() {
	sed -E \
	    -e "s/$BELL/^G/g" \
	    -e 's/time=[0-9.]+ ms/time=T ms/' \
	    -e 's/round-trip min\/avg\/max\/std-dev = .*/round-trip min\/avg\/max\/std-dev = M/' \
	    -e 's/round-trip min\/avg\/max\/stddev = .*/round-trip min\/avg\/max\/stddev = M/' \
	    -e 's/[[:space:]]+$//' -e '/^$/d'
}

run() { # $1 = bin, rest = args
	b=$1; shift
	echo "## $(basename "$b") $*"
	$TO "$b" "$@" >"$T/o" 2>"$T/e"
	echo "rc=$?"
	echo "[stdout]"
	norm <"$T/o"
	echo "[stderr]"
	norm <"$T/e"
}

emit() {
	run "$P" -A -c 1 127.0.0.1
	run "$P" -a -c 1 127.0.0.1
	run "$P" -C -c 1 127.0.0.1
	run "$P" -d -c 1 127.0.0.1
	run "$P" -L -c 1 127.0.0.1
	run "$P" -m 1 -c 1 127.0.0.1
	run "$P" -P abc -c 1 127.0.0.1
	run "$P" -R -c 1 127.0.0.1
	run "$P" -r -c 1 127.0.0.1
	run "$P" -t 1 -c 1 127.0.0.1
	run "$P" -z 1 -c 1 127.0.0.1
	run "$P" -i abc 127.0.0.1
	run "$P" -W abc 127.0.0.1
	run "$P" -t abc 127.0.0.1
	run "$P" -s abc 127.0.0.1
	run "$P" -p xyz 127.0.0.1
	run "$P" -M abc 127.0.0.1
	run "$P" -Q abc 127.0.0.1
	run "$P" -T abc 127.0.0.1
	run "$P" -c abc 127.0.0.1
	run "$P" -G 100 -g 200 127.0.0.1
	run "$P" -h abc 127.0.0.1
	run "$P" -z abc 127.0.0.1
	run "$P" -m abc 127.0.0.1
	run "$P" -k abc 127.0.0.1
	run "$P" -K abc 127.0.0.1
	run "$P" -b abc 127.0.0.1
	run "$P" -g abc 127.0.0.1
	run "$P" -G abc 127.0.0.1
	run "$P6" -a -c 1 ::1
	run "$P6" -b -c 1 ::1
	run "$P6" -C -c 1 ::1
	run "$P6" -d -c 1 ::1
	run "$P6" -k 1 -c 1 ::1
	run "$P6" -K 1 -c 1 ::1
	run "$P6" -o -c 1 ::1
	run "$P6" -z 1 -c 1 ::1
	run "$P6" -e 1 -c 1 ::1
	run "$P6" -O -c 1 ::1
	run "$P6" -u -c 1 ::1
	run "$P6" -y 1 -c 1 ::1
	run "$P6" -Y 1 -c 1 ::1
	run "$P6" -i abc ::1
	run "$P6" -s abc ::1
	run "$P6" -p xyz ::1
	run "$P6" -c abc ::1
	run "$P6" -h abc ::1
	run "$P6" -k abc ::1
	run "$P6" -K abc ::1
	run "$P6" -g abc ::1
	run "$P6" -W abc ::1
	run "$P6" -t 1 -c 1 ::1
}

if [ "$mode" = gen ]; then
	emit
	exit 0
fi

G=${B121_PING_GOLDEN:-}
if [ -z "$G" ]; then
	for c in /usr/local/share/B121/B121-ping-golden.txt \
	    "$(dirname "$0")/B121-ping-golden.txt"; do
		if [ -f "$c" ]; then G=$c; break; fi
	done
fi
[ -n "$G" ] || { echo "B121-PING-GATE FAIL no golden" >&2; exit 1; }

emit >"$T/out" 2>&1
if diff -u "$G" "$T/out" >"$T/diff" 2>&1; then
	echo "B121-PING-GATE PASS"
else
	echo "B121-PING-GATE FAIL (see diff)"
	head -80 "$T/diff"
	exit 1
fi
