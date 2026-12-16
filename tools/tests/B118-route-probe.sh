#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -u
R=${ROUTE:-/sbin/route}
mode=${1:-check}

T=$(mktemp -d "${TMPDIR:-/tmp}/b118rt.XXXXXX")
trap 'rm -rf "$T"' EXIT

txt() { sed -e 's/[[:space:]]*$//' -e '/^$/d'; }

run() {
	echo "## route $*"
	"$R" "$@" >"$T/o" 2>"$T/e"
	echo "rc=$?"
	echo "[stdout]"
	txt <"$T/o"
	echo "[stderr]"
	txt <"$T/e"
}

emit() {
	run -n get
	run -n get -bogus 127.0.0.1
	run -n get -prefixlen 33 127.0.0.1
	run -n get -prefixlen 8 127.0.0.1
	run -n get -ifscope bogus 127.0.0.1
	run -n get -interface bogus 127.0.0.1
	run -n get 300.1.1.1
}

if [ "$mode" = gen ]; then
	emit
	exit 0
fi

G=${B118_ROUTE_GOLDEN:-}
if [ -z "$G" ]; then
	for c in /usr/local/share/B118/B118-route-golden.txt \
	    "$(dirname "$0")/B118-route-golden.txt"; do
		if [ -f "$c" ]; then G=$c; break; fi
	done
fi
[ -n "$G" ] || { echo "B118-ROUTE-GATE FAIL no golden" >&2; exit 1; }

emit >"$T/out" 2>&1
if diff -u "$G" "$T/out" >"$T/diff" 2>&1; then
	echo "B118-ROUTE-GATE PASS"
else
	echo "B118-ROUTE-GATE FAIL (see diff)"
	head -60 "$T/diff"
	exit 1
fi
