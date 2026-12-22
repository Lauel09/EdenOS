#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# B120 traceroute probe: option letters that the macOS traceroute does
# not accept (-H -J -k -l -L -N -O -c -C), the remainder left after
# B101's DET/LIVE matrix. Usage text and exit status are pinned.
set -u
LC_ALL=C
export LC_ALL
N=${TRACEROUTE:-/usr/sbin/traceroute}
mode=${1:-check}

T=$(mktemp -d "${TMPDIR:-/tmp}/b120tr.XXXXXX")
trap 'rm -rf "$T"' EXIT

txt() { sed -e 's/[[:space:]]*$//' -e '/^$/d'; }

run() {
	echo "## traceroute $*"
	"$N" "$@" >"$T/o" 2>"$T/e" </dev/null
	echo "rc=$?"
	echo "[stdout]"
	txt <"$T/o" | sed "s|^$N:|traceroute:|"
	echo "[stderr]"
	txt <"$T/e" | sed "s|^$N:|traceroute:|"
}

emit() {
	run -H -n -m 1 -q 1 127.0.0.1
	run -J -n -m 1 -q 1 127.0.0.1
	run -k -n -m 1 -q 1 127.0.0.1
	run -l -n -m 1 -q 1 127.0.0.1
	run -L -n -m 1 -q 1 127.0.0.1
	run -N -n -m 1 -q 1 127.0.0.1
	run -O -n -m 1 -q 1 127.0.0.1
	run -c -n -m 1 -q 1 127.0.0.1
	run -C -n -m 1 -q 1 127.0.0.1
}

if [ "$mode" = gen ]; then
	emit
	exit 0
fi

G=${B120_TRACEROUTE_GOLDEN:-}
if [ -z "$G" ]; then
	for c in /usr/local/share/B120/B120-traceroute-golden.txt \
	    "$(dirname "$0")/B120-traceroute-golden.txt"; do
		if [ -f "$c" ]; then G=$c; break; fi
	done
fi
[ -n "$G" ] || { echo "B120-TRACEROUTE-GATE FAIL no golden" >&2; exit 1; }

emit >"$T/out" 2>&1
if diff -u "$G" "$T/out" >"$T/diff" 2>&1; then
	echo "B120-TRACEROUTE-GATE PASS"
else
	echo "B120-TRACEROUTE-GATE FAIL (see diff)"
	head -80 "$T/diff"
	exit 1
fi
