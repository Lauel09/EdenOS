#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# B119 ifconfig probe: parse and error paths left unpinned by B105/B107
# (illegal option, bad interface/keyword/address values, -a/-l with a bogus
# address family) diffed exactly against the macOS host golden. Display
# shapes are B105/B107; no interface state is changed here.
set -u
LC_ALL=C
export LC_ALL
I=${IFCONFIG:-/usr/sbin/ifconfig}
mode=${1:-check}

T=$(mktemp -d "${TMPDIR:-/tmp}/b119if.XXXXXX")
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
	run -Z
	run lo0 -Z
	run bogus0
	run lo0 bogus
	run lo0 inet bogus-address
	run -a bogus
	run -l bogus
}

if [ "$mode" = gen ]; then
	emit
	exit 0
fi

G=${B119_IFCONFIG_GOLDEN:-}
if [ -z "$G" ]; then
	for c in /usr/local/share/B119/B119-ifconfig-golden.txt \
	    "$(dirname "$0")/B119-ifconfig-golden.txt"; do
		if [ -f "$c" ]; then G=$c; break; fi
	done
fi
[ -n "$G" ] || { echo "B119-IFCONFIG-GATE FAIL no golden" >&2; exit 1; }

emit >"$T/out" 2>&1
if diff -u "$G" "$T/out" >"$T/diff" 2>&1; then
	echo "B119-IFCONFIG-GATE PASS"
else
	echo "B119-IFCONFIG-GATE FAIL (see diff)"
	head -60 "$T/diff"
	exit 1
fi
