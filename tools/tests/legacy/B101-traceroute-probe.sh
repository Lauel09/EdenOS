#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -u
N=${TRACEROUTE:-/usr/sbin/traceroute}
mode=${1:-check}

T=$(mktemp -d "${TMPDIR:-/tmp}/b101tr.XXXXXX")
trap 'rm -rf "$T"' EXIT

norm() {
	sed "s|^$N:|traceroute:|"
}

normtime() {
	sed -E 's/[0-9]+\.[0-9]+ ms/T ms/g; s/^[_0-9a-f]{16,}$/HEX/'
}

run() {
	echo "## traceroute $*"
	"$N" "$@" > "$T/r.out" 2>&1
	rc=$?
	normtime < "$T/r.out" | norm
	echo "## rc=$rc"
}

live() {
	echo "## traceroute $*"
	"$N" "$@" > "$T/l.out" 2>&1
	rc=$?
	normtime < "$T/l.out" | norm
	echo "## rc=$rc"
}

emit_det() {
	echo "## DET"
	run
	run -h
	run -Z 127.0.0.1
	run -m
	run -q
	run -s
	run -i
	run -A
	run 127.0.0.1 60 extra
	run bogus.invalid
	run ::1
	run -m 0 127.0.0.1
	run -m 256 127.0.0.1
	run -m -1 127.0.0.1
	run -m abc 127.0.0.1
	run -m 1abc 127.0.0.1
	run -m 999999999999999999999 127.0.0.1
	run -m 4294967296 127.0.0.1
	run -f 0 127.0.0.1
	run -f -1 127.0.0.1
	run -f abc 127.0.0.1
	run -f 300 127.0.0.1
	run -f 2 -m 1 127.0.0.1
	run -f 255 127.0.0.1
	run -M 0 127.0.0.1
	run -M abc 127.0.0.1
	run -q 0 127.0.0.1
	run -q -1 127.0.0.1
	run -q abc 127.0.0.1
	run -q 99999999999999999999 127.0.0.1
	run -w 0 127.0.0.1
	run -w -1 127.0.0.1
	run -w abc 127.0.0.1
	run -w 99999999999999999999 127.0.0.1
	run -t 256 127.0.0.1
	run -t -1 127.0.0.1
	run -t abc 127.0.0.1
	run -p 0 127.0.0.1
	run -p 70000 127.0.0.1
	run -p -1 127.0.0.1
	run -p abc 127.0.0.1
	run -p 99999999999999999999 127.0.0.1
	run -z -1 127.0.0.1
	run -z abc 127.0.0.1
	run -z 3600001 127.0.0.1
	run -s bogus 127.0.0.1
	run -s 999.1.1.1 127.0.0.1
	run -s 192.0.2.99 -m 1 127.0.0.1
	run -i bogus0 -m 1 127.0.0.1
	run -i '' -m 1 127.0.0.1
	run -g bogus 127.0.0.1
	run -g 999.1.1.1 127.0.0.1
	run -g 127.0.0.1 -g 127.0.0.1 -g 127.0.0.1 -g 127.0.0.1 -g 127.0.0.1 -g 127.0.0.1 -g 127.0.0.1 -g 127.0.0.1 -g 127.0.0.1 127.0.0.1
	run -P bogus 127.0.0.1
	run -P 999 127.0.0.1
	run -P 256 127.0.0.1
	run -P 0 127.0.0.1
	run -P -1 127.0.0.1
	run -P tcp -n -m 1 -q 1 127.0.0.1
	run -P 6 -n -m 1 -q 1 127.0.0.1
	run -P tcp bogus.invalid
	run -n 127.0.0.1 0
	run -n 127.0.0.1 -5
	run -n 127.0.0.1 abc
	run -n 127.0.0.1 12abc
	run -n 127.0.0.1 27
	run -n 127.0.0.1 70000
	run -n 127.0.0.1 32769
	run -n 127.0.0.1 99999999999999999999
	run -I -n 127.0.0.1 47
	run -P gre -n -m 1 -q 1 -w 1 127.0.0.1 8
	run -a -m 0 127.0.0.1
}

emit_live() {
	echo "## LIVE"
	live -n -m 1 -q 1 127.0.0.1
	live -n -m 2 -q 3 127.0.0.1
	live -I -n -m 1 -q 1 127.0.0.1
	live -n -m 1 -q 1 127.0.0.1 60
	live -f 2 -m 3 -q 1 -n 127.0.0.1
	live -M 2 -m 2 -n -q 1 127.0.0.1
	live -n -m 1 -q 1 localhost
	live -m 1 -q 1 localhost
	live -m 1 -q 1 127.0.0.1
	live -- 127.0.0.1
	live -x -n -m 1 -q 1 127.0.0.1
	live -v -n -m 1 -q 1 127.0.0.1
	live -v -I -n -m 1 -q 1 127.0.0.1
	live -E -n -m 1 -q 1 127.0.0.1
	live -S -n -m 1 -q 1 127.0.0.1
	live -S -P gre -n -m 1 -q 1 -w 1 127.0.0.1
	live -D -n -m 1 -q 1 127.0.0.1
	live -D -I -n -m 1 -q 1 127.0.0.1
	live -a -n -m 1 -q 1 127.0.0.1
	live -A bogus.invalid -n -m 1 -q 1 127.0.0.1
	live -s 127.0.0.1 -n -m 1 -q 1 127.0.0.1
	live -s localhost -n -m 1 -q 1 127.0.0.1
	live -i lo0 -n -m 1 -q 1 127.0.0.1
	live -P udp -n -m 1 -q 1 127.0.0.1
	live -P icmp -n -m 1 -q 1 127.0.0.1
	live -P 17 -n -m 1 -q 1 -w 1 127.0.0.1
	live -P 1 -n -m 1 -q 1 -w 1 127.0.0.1
	live -P gre -n -m 1 -q 1 -w 1 127.0.0.1
	live -d -n -m 1 -q 1 127.0.0.1
	live -r -n -m 1 -q 1 127.0.0.1
	live -F -n -m 1 -q 1 127.0.0.1
	live -e -n -m 1 -q 1 127.0.0.1
	live -t 255 -n -m 1 -q 1 127.0.0.1
	live -p 12345 -n -m 1 -q 1 127.0.0.1
	live -z 0 -n -m 1 -q 1 127.0.0.1
	live -w 1 -n -m 1 -q 1 127.0.0.1
	live -q 5 -n -m 1 127.0.0.1
	live -n -m 1 -q 1 2130706433
	live -n -m 1 -q 1 127.0.0.1 32768
}

if [ "$mode" = gen ]; then
	emit_det
	emit_live
	exit 0
fi

G=${B101_TR_GOLDEN:-}
if [ -z "$G" ]; then
	for c in /usr/local/share/B101/B101-traceroute-golden.txt \
	    "$(dirname "$0")/B101-traceroute-golden.txt"; do
		if [ -f "$c" ]; then G=$c; break; fi
	done
fi
[ -n "$G" ] || { echo "B101-TR-GATE FAIL no golden" >&2; exit 1; }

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
	echo "B101-TR-GATE PASS"
else
	echo "B101-TR-GATE FAIL (see diff)"
	exit 1
fi
