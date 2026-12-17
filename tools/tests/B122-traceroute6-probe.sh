#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# B122 traceroute6 probe: option/argument error surface (no packet sent).
set -u
LC_ALL=C
export LC_ALL
TR6=${TRACEROUTE6:-/usr/sbin/traceroute6}
mode=${1:-check}

T=$(mktemp -d "${TMPDIR:-/tmp}/b122tr6.XXXXXX")
trap 'rm -rf "$T"' EXIT

TO=
if command -v timeout >/dev/null 2>&1; then TO="timeout 10"; fi

norm() {
	sed -e "s|^$TR6: |traceroute6: |" -e 's/[[:space:]]*$//'
}

run() {
	echo "## traceroute6 $*"
	$TO "$TR6" "$@" >"$T/o" 2>"$T/e"
	echo "rc=$?"
	echo "[stdout]"
	norm <"$T/o"
	echo "[stderr]"
	norm <"$T/e"
}

emit() {
	run
	run -Z
	run -A
	run -m 0 ::1
	run -m 256 ::1
	run -m abc ::1
	run -f 256 ::1
	run -f abc ::1
	run -f 10 -m 5 ::1
	run -q 0 ::1
	run -q abc ::1
	run -w 0 ::1
	run -w abc ::1
	run -p 0 ::1
	run -p 70000 ::1
	run -p abc ::1
	run -i 70000 ::1
	run -i abc ::1
	run -t 256 ::1
	run -t abc ::1
	run -s bogus ::1
	run -g bogus ::1
	run -g 127.0.0.1 ::1
	run -g ::1 ::1
	run 127.0.0.1
	run ::1 abc
	run ::1 70000
	run ::1 100 200
	run -n
	run -l
	run -E
	run -d
	run -v
	run -T
	run -U
	run -N
	run -I
}

if [ "$mode" = gen ]; then
	emit
	exit 0
fi

G=${B122_TRACEROUTE6_GOLDEN:-}
if [ -z "$G" ]; then
	for c in /usr/local/share/B122/B122-traceroute6-golden.txt \
	    "$(dirname "$0")/B122-traceroute6-golden.txt"; do
		if [ -f "$c" ]; then G=$c; break; fi
	done
fi
[ -n "$G" ] || { echo "B122-TRACEROUTE6-GATE FAIL no golden" >&2; exit 1; }

emit >"$T/out" 2>&1
if diff -u "$G" "$T/out" >"$T/diff" 2>&1; then
	echo "B122-TRACEROUTE6-GATE PASS"
else
	echo "B122-TRACEROUTE6-GATE FAIL (see diff)"
	head -80 "$T/diff"
	exit 1
fi
