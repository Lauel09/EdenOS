#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# B119 ping/ping6 probe: loopback output shapes (reply, statistics,
# round-trip lines, -q, -s 0/1, -o, -A, -t, -W, zero/negative counts) with
# timings normalized. Byte-exact option errors are B118's; oversized and
# unreachable network paths are not pinned (machine/privilege state).
set -u
LC_ALL=C
export LC_ALL
P=${PING:-/sbin/ping}
P6=${PING6:-/sbin/ping6}
mode=${1:-check}

T=$(mktemp -d "${TMPDIR:-/tmp}/b119ping.XXXXXX")
trap 'rm -rf "$T"' EXIT

TO=
if command -v timeout >/dev/null 2>&1; then TO="timeout 30"; fi

norm() {
	sed -E \
	    -e '/you need -b to increase socket buffer size/d' \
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
	run "$P" -c 1 127.0.0.1
	run "$P" -q -c 1 127.0.0.1
	run "$P" -s 0 -c 1 127.0.0.1
	run "$P" -s 1 -c 1 127.0.0.1
	run "$P" -c 0 127.0.0.1
	run "$P" -c -1 127.0.0.1
	run "$P" -c 1 -o 127.0.0.1
	run "$P" -c 1 -A 127.0.0.1
	run "$P" -c 1 -t 5 127.0.0.1
	run "$P" -c 1 -W 1 127.0.0.1
	run "$P6" -c 1 ::1
	run "$P6" -q -c 1 ::1
	run "$P6" -c 0 ::1
	run "$P6" -s 0 -c 1 ::1
	run "$P6" -s 65507 -c 1 ::1
}

if [ "$mode" = gen ]; then
	emit
	exit 0
fi

G=${B119_PING_GOLDEN:-}
if [ -z "$G" ]; then
	for c in /usr/local/share/B119/B119-ping-golden.txt \
	    "$(dirname "$0")/B119-ping-golden.txt"; do
		if [ -f "$c" ]; then G=$c; break; fi
	done
fi
[ -n "$G" ] || { echo "B119-PING-GATE FAIL no golden" >&2; exit 1; }

emit >"$T/out" 2>&1
if diff -u "$G" "$T/out" >"$T/diff" 2>&1; then
	echo "B119-PING-GATE PASS"
else
	echo "B119-PING-GATE FAIL (see diff)"
	head -80 "$T/diff"
	exit 1
fi
