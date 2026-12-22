#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# B121 host probe: remaining no-query paths left unpinned by B117/B120:
# -4 and -6 without a name, an empty -t type and -c class, negative
# -m/-N/-W/-R values, and an illegal -x. No lookup is made.
set -u
LC_ALL=C
export LC_ALL
H=${HOST:-/usr/bin/host}
mode=${1:-check}

T=$(mktemp -d "${TMPDIR:-/tmp}/b121host.XXXXXX")
trap 'rm -rf "$T"' EXIT

txt() { sed -e 's/[[:space:]]*$//' -e '/^$/d'; }

run() {
	echo "## host $*"
	"$H" "$@" >"$T/o" 2>"$T/e" </dev/null
	echo "rc=$?"
	echo "[stdout]"
	txt <"$T/o" | sed "s|^$H:|host:|"
	echo "[stderr]"
	txt <"$T/e" | sed "s|^$H:|host:|"
}

emit() {
	run -4
	run -6
	run -x
	run -t ''
	run -c ''
	run -m -1
	run -N -1
	run -W -1
	run -R -1
	run -t A
	run -t any
	run -c IN
	run -4 -t A
	run -6 -c IN
}

if [ "$mode" = gen ]; then
	emit
	exit 0
fi

G=${B121_HOST_GOLDEN:-}
if [ -z "$G" ]; then
	for c in /usr/local/share/B121/B121-host-golden.txt \
	    "$(dirname "$0")/B121-host-golden.txt"; do
		if [ -f "$c" ]; then G=$c; break; fi
	done
fi
[ -n "$G" ] || { echo "B121-HOST-GATE FAIL no golden" >&2; exit 1; }

emit >"$T/out" 2>&1
if diff -u "$G" "$T/out" >"$T/diff" 2>&1; then
	echo "B121-HOST-GATE PASS"
else
	echo "B121-HOST-GATE FAIL (see diff)"
	head -80 "$T/diff"
	exit 1
fi
