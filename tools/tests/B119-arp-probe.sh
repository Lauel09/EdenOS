#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# B119 arp probe: host/option/error paths left unpinned by B118's matrix
# (-x, hostname without -a, -f files, -s/-d operand errors, -i bogus).
# Only lo0 and failing lookups are touched; no neighbor entry is changed.
set -u
LC_ALL=C
export LC_ALL
A=${ARP:-/usr/sbin/arp}
mode=${1:-check}

T=$(mktemp -d "${TMPDIR:-/tmp}/b119arp.XXXXXX")
trap 'rm -rf "$T"' EXIT

txt() { sed -e 's/[[:space:]]*$//' -e '/^$/d'; }

run() {
	echo "## arp $*"
	"$A" "$@" >"$T/o" 2>"$T/e"
	echo "rc=$?"
	echo "[stdout]"
	txt <"$T/o" | sed "s|^$A:|arp:|"
	echo "[stderr]"
	txt <"$T/e" | sed "s|^$A:|arp:|"
}

emit() {
	run -x
	run -n 127.0.0.1
	run 127.0.0.1
	run -i lo0 -a -n
	run -f /nonexistent
	run -f /dev/null
	run -a bogus
	run -s 127.0.0.1
	run -s 127.0.0.1 bogus
	run -s nosuch.invalid 1:2:3:4:5:6
	run -d 127.0.0.1
	run -d nosuch.invalid
	run -i bogus -a
	run -l
}

if [ "$mode" = gen ]; then
	emit
	exit 0
fi

G=${B119_ARP_GOLDEN:-}
if [ -z "$G" ]; then
	for c in /usr/local/share/B119/B119-arp-golden.txt \
	    "$(dirname "$0")/B119-arp-golden.txt"; do
		if [ -f "$c" ]; then G=$c; break; fi
	done
fi
[ -n "$G" ] || { echo "B119-ARP-GATE FAIL no golden" >&2; exit 1; }

emit >"$T/out" 2>&1
if diff -u "$G" "$T/out" >"$T/diff" 2>&1; then
	echo "B119-ARP-GATE PASS"
else
	echo "B119-ARP-GATE FAIL (see diff)"
	head -80 "$T/diff"
	exit 1
fi
