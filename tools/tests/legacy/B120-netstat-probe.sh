#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# B120 netstat probe: interface byte counters (-i -b -n -I lo0, every
# digit replaced by N and column padding collapsed so field order and the
# address text are pinned while counters and their widths are free), the
# -q message, an illegal option and a missing -w argument. Socket listings
# and live tables are not pinned.
set -u
LC_ALL=C
export LC_ALL
N=${NETSTAT:-/usr/sbin/netstat}
mode=${1:-check}

T=$(mktemp -d "${TMPDIR:-/tmp}/b120ns.XXXXXX")
trap 'rm -rf "$T"' EXIT

txt() { sed -e 's/[[:space:]]*$//' -e '/^$/d'; }

ndig() { sed -e 's/[0-9]/N/g' -e 's/NN*/N/g' -e 's/  */ /g' -e 's/^ //' -e 's/ $//'; }

run() {
	echo "## netstat $*"
	"$N" "$@" >"$T/o" 2>"$T/e" </dev/null
	echo "rc=$?"
	echo "[stdout]"
	txt <"$T/o" | sed "s|^$N:|netstat:|" | ndig
	echo "[stderr]"
	txt <"$T/e" | sed "s|^$N:|netstat:|" | ndig
}

emit() {
	run -i -b -n -I lo0
	run -q lo0
	run -M
	run -I lo0 -w
}

if [ "$mode" = gen ]; then
	emit
	exit 0
fi

G=${B120_NETSTAT_GOLDEN:-}
if [ -z "$G" ]; then
	for c in /usr/local/share/B120/B120-netstat-golden.txt \
	    "$(dirname "$0")/B120-netstat-golden.txt"; do
		if [ -f "$c" ]; then G=$c; break; fi
	done
fi
[ -n "$G" ] || { echo "B120-NETSTAT-GATE FAIL no golden" >&2; exit 1; }

emit >"$T/out" 2>&1
if diff -u "$G" "$T/out" >"$T/diff" 2>&1; then
	echo "B120-NETSTAT-GATE PASS"
else
	echo "B120-NETSTAT-GATE FAIL (see diff)"
	head -80 "$T/diff"
	exit 1
fi
