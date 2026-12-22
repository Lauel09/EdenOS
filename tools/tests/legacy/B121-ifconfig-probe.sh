#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# B121 ifconfig probe: display and flag shapes left unpinned by
# B105/B107 (-v lo0, -a -v, -C, -L, -X) and B119/B120 (error paths):
# -m media/capabilities, -m -v together, -u/-d with an interface,
# the -d/-u conflict, -X with a missing argument and a no-match
# pattern, and -m/-v given as interface parameters. No interface state
# is changed.
set -u
LC_ALL=C
export LC_ALL
I=${IFCONFIG:-/sbin/ifconfig}
mode=${1:-check}

T=$(mktemp -d "${TMPDIR:-/tmp}/b121if.XXXXXX")
trap 'rm -rf "$T"' EXIT

txt() { sed -e 's/[[:space:]]*$//' -e '/^$/d'; }

run() {
	echo "## ifconfig $*"
	"$I" "$@" >"$T/o" 2>"$T/e"
	echo "rc=$?"
	echo "[stdout]"
	txt <"$T/o" | sed "s|^$I:|ifconfig:|"
	echo "[stderr]"
	txt <"$T/e" | sed "s|^$I:|ifconfig:|"
}

emit() {
	run -X
	run -X bogus
	run -d lo0
	run -u lo0
	run -m lo0
	run -d -u lo0
	run -u -d lo0
	run -l -d -u
	run -a -d -u
	run lo0 -m
	run lo0 -v
}

if [ "$mode" = gen ]; then
	emit
	exit 0
fi

G=${B121_IFCONFIG_GOLDEN:-}
if [ -z "$G" ]; then
	for c in /usr/local/share/B121/B121-ifconfig-golden.txt \
	    "$(dirname "$0")/B121-ifconfig-golden.txt"; do
		if [ -f "$c" ]; then G=$c; break; fi
	done
fi
[ -n "$G" ] || { echo "B121-IFCONFIG-GATE FAIL no golden" >&2; exit 1; }

emit >"$T/out" 2>&1
if diff -u "$G" "$T/out" >"$T/diff" 2>&1; then
	echo "B121-IFCONFIG-GATE PASS"
else
	echo "B121-IFCONFIG-GATE FAIL (see diff)"
	head -80 "$T/diff"
	exit 1
fi
