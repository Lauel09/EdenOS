#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -u
N=${TRACEROUTE:-/usr/sbin/traceroute}
mode=${1:-check}

T=$(mktemp -d "${TMPDIR:-/tmp}/b95tr.XXXXXX")
trap 'rm -rf "$T"' EXIT

norm() {
	sed "s|^$N:|traceroute:|"
}

normtime() {
	sed -E 's/[0-9]+\.[0-9]+ ms/T ms/g'
}

run() {
	echo "## traceroute $*"
	"$N" "$@" > "$T/r.out" 2>&1
	rc=$?
	norm < "$T/r.out"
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
	run bogus.invalid
	run -m 0 127.0.0.1
	run -q 0 127.0.0.1
	run -f 0 127.0.0.1
	run -f 300 127.0.0.1
	run -m 300 127.0.0.1
	run -p 0 127.0.0.1
	run -p 70000 127.0.0.1
	run -w 0 127.0.0.1
	run -t 256 127.0.0.1
	run -n -m 1 127.0.0.1 8
	run -I -n -m 1 127.0.0.1 8
	run -i bogus0 -m 1 127.0.0.1
	run -s 192.0.2.99 -m 1 127.0.0.1
	run -z abc 127.0.0.1
	run -f abc 127.0.0.1
}

emit_live() {
	echo "## LIVE"
	live -n -m 1 -q 1 127.0.0.1
	live -n -m 2 -q 3 127.0.0.1
	live -I -n -m 1 -q 1 127.0.0.1
	live -n -m 1 -q 1 127.0.0.1 60
	live -f 2 -m 3 -q 1 -n 127.0.0.1
}

if [ "$mode" = gen ]; then
	emit_det
	emit_live
	exit 0
fi

G=${B95_TR_GOLDEN:-}
if [ -z "$G" ]; then
	for c in /usr/local/share/B95/B95-traceroute-golden.txt \
	    "$(dirname "$0")/B95-traceroute-golden.txt"; do
		if [ -f "$c" ]; then G=$c; break; fi
	done
fi
[ -n "$G" ] || { echo "B95-TR-GATE FAIL no golden" >&2; exit 1; }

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
	echo "B95-TR-GATE PASS"
else
	echo "B95-TR-GATE FAIL (see diff)"
	exit 1
fi
