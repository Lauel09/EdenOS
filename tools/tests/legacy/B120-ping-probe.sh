#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# B120 ping/ping6 probe: output and option shapes left unpinned by B118
# (getopt/usage matrix) and B119 (loopback shapes): -n/-v/-p/-S/-i and
# -D for ping, -r/-R/-p/-S/-I/-i and the oversize send failure for ping6,
# with timings and the audible bell normalized. Network-dependent and
# privileged paths are not pinned.
set -u
LC_ALL=C
export LC_ALL
P=${PING:-/sbin/ping}
P6=${PING6:-/sbin/ping6}
mode=${1:-check}

T=$(mktemp -d "${TMPDIR:-/tmp}/b120ping.XXXXXX")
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
	run "$P" -n -c 1 127.0.0.1
	run "$P" -v -c 1 127.0.0.1
	run "$P" -p ff -c 1 127.0.0.1
	run "$P" -S 127.0.0.1 -c 1 127.0.0.1
	run "$P" -i 0.5 -c 1 127.0.0.1
	run "$P" -D -c 1 127.0.0.1
	run "$P" -M 1 -c 1 127.0.0.1
	run "$P" -k
	run "$P" -G
	run "$P" -g 0.0.0.0
	run "$P" -T 1 -c 1 127.0.0.1
	run "$P" -I lo0 -c 1 127.0.0.1
	run "$P" -b 127.0.0.1 -c 1 127.0.0.1
	run "$P6" -n -c 1 ::1
	run "$P6" -p ff -c 1 ::1
	run "$P6" -S ::1 -c 1 ::1
	run "$P6" -I lo0 -c 1 ::1
	run "$P6" -i 0.5 -c 1 ::1
	run "$P6" -r -c 1 ::1
	run "$P6" -R -c 1 ::1
	run "$P6" -Q 1
	run "$P6" -T 1
	run "$P6" -s 65508 -c 1 ::1
}

if [ "$mode" = gen ]; then
	emit
	exit 0
fi

G=${B120_PING_GOLDEN:-}
if [ -z "$G" ]; then
	for c in /usr/local/share/B120/B120-ping-golden.txt \
	    "$(dirname "$0")/B120-ping-golden.txt"; do
		if [ -f "$c" ]; then G=$c; break; fi
	done
fi
[ -n "$G" ] || { echo "B120-PING-GATE FAIL no golden" >&2; exit 1; }

emit >"$T/out" 2>&1
if diff -u "$G" "$T/out" >"$T/diff" 2>&1; then
	echo "B120-PING-GATE PASS"
else
	echo "B120-PING-GATE FAIL (see diff)"
	head -80 "$T/diff"
	exit 1
fi
