#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -u
N=${TRACEROUTE6:-/usr/sbin/traceroute6}
mode=${1:-check}

T=$(mktemp -d "${TMPDIR:-/tmp}/b101tr6.XXXXXX")
trap 'rm -rf "$T"' EXIT

norm() {
	sed "s|^$N:|traceroute6:|"
}

normtime() {
	sed -E 's/[0-9]+\.[0-9]+ ms/T ms/g; s/^[_0-9a-f]{16,}$/HEX/'
}

run() {
	echo "## traceroute6 $*"
	"$N" "$@" > "$T/r.out" 2>&1
	rc=$?
	normtime < "$T/r.out" | norm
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
	run -h
	run -Z ::1
	run -m
	run -q
	run -s
	run -p
	run ::1 40 extra
	run bogus.invalid
	run -n -m 1 -q 1 127.0.0.1
	run -m -1 ::1
	run -m abc ::1
	run -m 0 ::1
	run -m 300 ::1
	run -m 99999999999 ::1
	run -f -1 ::1
	run -f abc ::1
	run -f 300 ::1
	run -f 255 ::1
	run -f 3 -m 2 ::1
	run -q 0 ::1
	run -q abc ::1
	run -w 0 ::1
	run -w -1 ::1
	run -w abc ::1
	run -t 256 ::1
	run -t -1 ::1
	run -t abc ::1
	run -p 0 ::1
	run -p 70000 ::1
	run -p -1 ::1
	run -p abc ::1
	run -i abc ::1
	run -i -1 ::1
	run -i 70000 ::1
	run -s bogus ::1
	run -s 127.0.0.1 ::1
	run -s localhost ::1
	run -g foo ::1
	run -g ::1 -n -m 1 -q 1 ::1
	run -g localhost ::1
	run -T bogus.invalid
	run -T -m 0 ::1
	run -n ::1 abc
	run -n ::1 -5
	run -n ::1 65535
	run -n ::1 70000
}

emit_live() {
	echo "## LIVE"
	live -n -m 1 -q 1 ::1
	live -n -m 2 -q 2 ::1
	live -I -n -m 1 -q 1 ::1
	live -n -m 1 -q 1 ::1 40
	live -v -n -m 1 -q 1 ::1
	live -n -m 1 -q 1 -p 12345 ::1
	live -n -m 1 -q 1 -p 1 ::1
	live -f 2 -n -m 2 -q 1 ::1
	live -f 0 -n -m 1 -q 1 ::1
	live -f 0 -m 0 -n -q 1 ::1
	live -n -m 1 -q 1 -w 1 ::1
	live -e -n -m 1 -q 1 ::1
	live -n -m 1 -q 1 -s ::1 ::1
	live -s fe80::1 -n -m 1 -q 1 ::1
	live -s 0:0:0:0:0:0:0:1 -n -m 1 -q 1 ::1
	live -m 1 -q 1 ::1
	live -l -m 1 -q 1 ::1
	live -l -n -m 1 -q 1 ::1
	live -n -m 1 -q 1 localhost
	live -m 1 -q 1 localhost
	live -r -n -m 1 -q 1 ::1
	live -d -n -m 1 -q 1 ::1
	live -E -n -m 1 -q 1 ::1
	live -U -n -m 1 -q 1 ::1
	live -U -I -n -m 1 -q 1 ::1
	live -I -U -n -m 1 -q 1 ::1
	live -N -n -m 1 -q 1 -w 1 ::1
	live -a -n -m 1 -q 1 ::1
	live -A bogus.invalid -n -m 1 -q 1 ::1
	live -i 0 -n -m 1 -q 1 ::1
	live -i 65535 -n -m 1 -q 1 ::1
	live -n -m 1 -q 1 ::1 0
	live -n -m 1 -q 1 ::1 19
	live -n -m 1 -q 1 ::1 1000
	live -T -n -m 1 -q 1 ::1
	live -T -n -m 1 -q 1 ::1 40
	live -T -n -m 1 -q 1 ::1 5
}

if [ "$mode" = gen ]; then
	emit_det
	emit_live
	exit 0
fi

G=${B101_TR6_GOLDEN:-}
if [ -z "$G" ]; then
	for c in /usr/local/share/B101/B101-traceroute6-golden.txt \
	    "$(dirname "$0")/B101-traceroute6-golden.txt"; do
		if [ -f "$c" ]; then G=$c; break; fi
	done
fi
[ -n "$G" ] || { echo "B101-TR6-GATE FAIL no golden" >&2; exit 1; }

sed -n '/^## DET$/,/^## LIVE$/p' "$G" | sed '$d' > "$T/g.det"
sed -n '/^## LIVE$/,$p' "$G" > "$T/g.live"

emit_det > "$T/o.det" 2>&1
fail=0
if ! diff -u "$T/g.det" "$T/o.det" > "$T/d.det"; then
	echo "DET differs:"
	head -200 "$T/d.det"
	fail=1
fi

if [ "$(id -u)" = 0 ] || [ -u "$N" ]; then
	emit_live > "$T/o.live" 2>&1
	if ! diff -u "$T/g.live" "$T/o.live" > "$T/d.live"; then
		echo "LIVE differs:"
		head -200 "$T/d.live"
		fail=1
	fi
else
	echo "LIVE skip (unprivileged)"
fi

if [ $fail = 0 ]; then
	echo "B101-TR6-GATE PASS"
else
	echo "B101-TR6-GATE FAIL (see diff)"
	exit 1
fi
