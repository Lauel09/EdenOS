#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -u
N=${TRACEROUTE6:-/usr/sbin/traceroute6}
mode=${1:-check}

T=$(mktemp -d "${TMPDIR:-/tmp}/b95tr6.XXXXXX")
trap 'rm -rf "$T"' EXIT

norm() {
	sed "s|^$N:|traceroute6:|"
}

normtime() {
	sed -E 's/[0-9]+\.[0-9]+ ms/T ms/g'
}

run() {
	echo "## traceroute6 $*"
	"$N" "$@" > "$T/r.out" 2>&1
	rc=$?
	norm < "$T/r.out"
	echo "## rc=$rc"
}

live() {
	echo "## traceroute6 $*"
	"$N" "$@" > "$T/l.out" 2>&1
	rc=$?
	normtime < "$T/l.out" | norm
	echo "## rc=$rc"
}

emit_det() {
	echo "## DET"
	run
	run bogus.invalid
	run -f 300 ::1
	run -m 300 ::1
	run -q 0 ::1
	run -p 0 ::1
	run -p 70000 ::1
	run -w 0 ::1
	run -t 256 ::1
	run -i 70000 ::1
	run -f 3 -m 2 ::1
	run -Z ::1
	run ::1 70000
}

emit_live() {
	echo "## LIVE"
	live -n -m 1 -q 1 ::1
	live -n -m 2 -q 2 ::1
	live -I -n -m 1 -q 1 ::1
	live -n -m 1 -q 1 ::1 40
	live -v -n -m 1 -q 1 ::1
	live -n -m 1 -q 1 -p 12345 ::1
	live -f 2 -n -m 2 -q 1 ::1
	live -n -m 1 -q 1 -w 1 ::1
	live -e -n -m 1 -q 1 ::1
	live -n -m 1 -q 1 -s ::1 ::1
}

if [ "$mode" = gen ]; then
	emit_det
	emit_live
	exit 0
fi

G=${B95_TR6_GOLDEN:-}
if [ -z "$G" ]; then
	for c in /usr/local/share/B95/B95-traceroute6-golden.txt \
	    "$(dirname "$0")/B95-traceroute6-golden.txt"; do
		if [ -f "$c" ]; then G=$c; break; fi
	done
fi
[ -n "$G" ] || { echo "B95-TR6-GATE FAIL no golden" >&2; exit 1; }

sed -n '/^## DET$/,/^## LIVE$/p' "$G" | sed '$d' > "$T/g.det"
sed -n '/^## LIVE$/,$p' "$G" > "$T/g.live"

emit_det > "$T/o.det" 2>&1
fail=0
if ! diff -u "$T/g.det" "$T/o.det" > "$T/d.det"; then
	echo "DET differs:"
	head -30 "$T/d.det"
	fail=1
fi

if [ "$(id -u)" = 0 ] || [ -u "$N" ]; then
	emit_live > "$T/o.live" 2>&1
	if ! diff -u "$T/g.live" "$T/o.live" > "$T/d.live"; then
		echo "LIVE differs:"
		head -30 "$T/d.live"
		fail=1
	fi
else
	echo "LIVE skip (unprivileged)"
fi

if [ $fail = 0 ]; then
	echo "B95-TR6-GATE PASS"
else
	echo "B95-TR6-GATE FAIL (see diff)"
	exit 1
fi
