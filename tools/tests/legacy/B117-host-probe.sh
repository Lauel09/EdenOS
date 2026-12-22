#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -u
H=${HOST_CMD:-/usr/bin/host}
mode=${1:-check}

T=$(mktemp -d "${TMPDIR:-/tmp}/b117host.XXXXXX")
trap 'rm -rf "$T"' EXIT

txt() { sed -e 's/[[:space:]]*$//' -e '/^$/d'; }

run() {
	echo "## host $*"
	"$H" "$@" >"$T/o" 2>"$T/e"
	echo "rc=$?"
	echo "[stdout]"
	txt <"$T/o"
	echo "[stderr]"
	txt <"$T/e"
}

emit() {
	run
	run -V
	run -t BOGUS localhost
	run -c BOGUS localhost
	run -v -t BOGUS localhost
	run -t
	run -W
	run -R
	run -m
	run -N
	run -Y
}

if [ "$mode" = gen ]; then
	emit
	exit 0
fi

G=${B117_HOST_GOLDEN:-}
if [ -z "$G" ]; then
	for c in /usr/local/share/B117/B117-host-golden.txt \
	    "$(dirname "$0")/B117-host-golden.txt"; do
		if [ -f "$c" ]; then
			G=$c
			break
		fi
	done
fi
[ -n "$G" ] || { echo "B117-HOST-GATE FAIL no golden" >&2; exit 1; }

emit >"$T/got" 2>&1
if diff -u "$G" "$T/got" >"$T/d" 2>&1; then
	echo "B117-HOST-GATE PASS"
else
	echo "B117-HOST-GATE FAIL (golden diff)"
	head -40 "$T/d"
	exit 1
fi
