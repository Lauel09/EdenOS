#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# B123 nc probe: option-value errors, bound interface and source address.
set -u
LC_ALL=C
export LC_ALL
N=${NC:-/usr/bin/nc}
mode=${1:-check}

T=$(mktemp -d "${TMPDIR:-/tmp}/b123nc.XXXXXX")
trap 'rm -rf "$T"' EXIT

TO=
if command -v timeout >/dev/null 2>&1; then TO="timeout 10"; fi

norm() {
	sed -e "s|^$N: |nc: |" -e 's/[[:space:]]*$//'
}

run() {
	echo "## nc $*"
	$TO "$N" "$@" </dev/null >"$T/o" 2>"$T/e"
	echo "rc=$?"
	echo "[stdout]"
	norm <"$T/o"
	echo "[stderr]"
	norm <"$T/e"
}

emit() {
	run -i -1 127.0.0.1 1
	run -i abc 127.0.0.1 1
	run -i 0.5 127.0.0.1 1
	run -i 1x 127.0.0.1 1
	run -i 1e3 127.0.0.1 1
	run -i 2147483648 127.0.0.1 1
	run -i 4294967296 127.0.0.1 1
	run -i '' 127.0.0.1 1
	run -i 0 127.0.0.1 1
	run -i 1 127.0.0.1 1
	run -i ' 1' 127.0.0.1 1
	run -i '1 ' 127.0.0.1 1
	run -w -1 127.0.0.1 1
	run -w abc 127.0.0.1 1
	run -w 0.5 127.0.0.1 1
	run -w 2147483648 127.0.0.1 1
	run -w '' 127.0.0.1 1
	run -w 1 127.0.0.1 1
	run -b bogus 127.0.0.1 1
	run -b '' 127.0.0.1 1
	run -b lo0 127.0.0.1 1
	run -X bogus 127.0.0.1 1
	run -X 04 127.0.0.1 1
	run -X 6 127.0.0.1 1
	run -X 4 127.0.0.1 1
	run -X 5 127.0.0.1 1
	run -X connect 127.0.0.1 1
	run -s bogus 127.0.0.1 1
	run -s ... 127.0.0.1 1
	run -s 127.0.0.1 127.0.0.1 1
	run -s ::1 127.0.0.1 1
	run -s 127.0.0.1 -6 ::1 1
	run -s ::1 -6 ::1 1
	run -s 127.0.0.1 -l 0
	run -w 1 -z 127.0.0.1 1
	run -i 1 -z 127.0.0.1 1-2
	run -b lo0 -X 4 -w 1 127.0.0.1 1
}

if [ "$mode" = gen ]; then
	emit
	exit 0
fi

G=${B123_NC_GOLDEN:-}
if [ -z "$G" ]; then
	for c in /usr/local/share/B123/B123-nc-golden.txt \
	    "$(dirname "$0")/B123-nc-golden.txt"; do
		if [ -f "$c" ]; then G=$c; break; fi
	done
fi
[ -n "$G" ] || { echo "B123-NC-GATE FAIL no golden" >&2; exit 1; }

emit >"$T/out" 2>&1
if diff -u "$G" "$T/out" >"$T/diff" 2>&1; then
	echo "B123-NC-GATE PASS"
else
	echo "B123-NC-GATE FAIL (see diff)"
	head -80 "$T/diff"
	exit 1
fi
