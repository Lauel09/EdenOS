#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# B120 ifconfig probe: option and usage errors left unpinned by
# B105/B107 (display) and B119 (bad values): -h/-Z-style illegal options
# on the command line and after an interface, --help, -n, -g without a
# clone group, and a parameter with a missing argument. No interface
# state is changed.
set -u
LC_ALL=C
export LC_ALL
I=${IFCONFIG:-/sbin/ifconfig}
mode=${1:-check}

T=$(mktemp -d "${TMPDIR:-/tmp}/b120if.XXXXXX")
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
	run -h
	run lo0 -h
	run --help
	run -n lo0
	run -g bogus
	run -a -g bogus
}

if [ "$mode" = gen ]; then
	emit
	exit 0
fi

G=${B120_IFCONFIG_GOLDEN:-}
if [ -z "$G" ]; then
	for c in /usr/local/share/B120/B120-ifconfig-golden.txt \
	    "$(dirname "$0")/B120-ifconfig-golden.txt"; do
		if [ -f "$c" ]; then G=$c; break; fi
	done
fi
[ -n "$G" ] || { echo "B120-IFCONFIG-GATE FAIL no golden" >&2; exit 1; }

emit >"$T/out" 2>&1
if diff -u "$G" "$T/out" >"$T/diff" 2>&1; then
	echo "B120-IFCONFIG-GATE PASS"
else
	echo "B120-IFCONFIG-GATE FAIL (see diff)"
	head -60 "$T/diff"
	exit 1
fi
