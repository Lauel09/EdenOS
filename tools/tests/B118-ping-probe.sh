#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# B118 ping/ping6 probe: getopt and usage error matrix (no host, illegal
# option, missing option arguments, ping4 given an IPv6 literal, ping6
# given an IPv4 literal, oversized packet, bad -h increment) diffed
# exactly against the macOS host golden. Loopback edge cases are B99's.
set -u
P=${PING:-/sbin/ping}
P6=${PING6:-/sbin/ping6}
mode=${1:-check}

T=$(mktemp -d "${TMPDIR:-/tmp}/b118ping.XXXXXX")
trap 'rm -rf "$T"' EXIT

txt() { sed -e 's/[[:space:]]*$//' -e '/^$/d'; }

TO=
if command -v timeout >/dev/null 2>&1; then TO="timeout 30"; fi

run() { # $1 = bin, rest = args
	b=$1; shift
	echo "## $(basename "$b") $*"
	$TO "$b" "$@" >"$T/o" 2>"$T/e"
	echo "rc=$?"
	echo "[stdout]"
	txt <"$T/o"
	echo "[stderr]"
	txt <"$T/e"
}

emit() {
	run "$P"
	run "$P" -Z
	run "$P" -c
	run "$P" -s
	run "$P" -t
	run "$P" -i
	run "$P" -W
	run "$P" -c 1 ::1
	run "$P" -s 70000 127.0.0.1
	run "$P" -c 1 -h 127.0.0.1
	run "$P6"
	run "$P6" -Z
	run "$P6" -s
	run "$P6" -c 1 127.0.0.1
	run "$P6" -B lo0
}

if [ "$mode" = gen ]; then
	emit
	exit 0
fi

G=${B118_PING_GOLDEN:-}
if [ -z "$G" ]; then
	for c in /usr/local/share/B118/B118-ping-golden.txt \
	    "$(dirname "$0")/B118-ping-golden.txt"; do
		if [ -f "$c" ]; then G=$c; break; fi
	done
fi
[ -n "$G" ] || { echo "B118-PING-GATE FAIL no golden" >&2; exit 1; }

emit >"$T/out" 2>&1
if diff -u "$G" "$T/out" >"$T/diff" 2>&1; then
	echo "B118-PING-GATE PASS"
else
	echo "B118-PING-GATE FAIL (see diff)"
	head -60 "$T/diff"
	exit 1
fi
