#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# B119 route probe: loopback get paths beyond B118's error matrix.
# The kernel metrics line (pipe sizes, rtt, mtu, expire) is machine state
# and normalized; the route/destination/interface/flags lines are pinned.
set -u
LC_ALL=C
export LC_ALL
R=${ROUTE:-/sbin/route}
mode=${1:-check}

T=$(mktemp -d "${TMPDIR:-/tmp}/b119rt.XXXXXX")
trap 'rm -rf "$T"' EXIT

norm() {
	sed -E \
	    -e 's/^ +[0-9]+ +[0-9]+ +[0-9]+ +[0-9]+ +[0-9]+ +[0-9]+ +[0-9]+ +[0-9]+ *$/ METRICS/' \
	    -e 's/[[:space:]]+$//' -e '/^$/d'
}

run() {
	echo "## route $*"
	"$R" "$@" >"$T/o" 2>"$T/e"
	echo "rc=$?"
	echo "[stdout]"
	norm <"$T/o" | sed "s|^$R:|route:|"
	echo "[stderr]"
	norm <"$T/e" | sed "s|^$R:|route:|"
}

emit() {
	run -n get 127.0.0.1
	run -n get -inet 127.0.0.1
	run -n get ::1
	run -n get -prefixlen 33 127.0.0.1
}

if [ "$mode" = gen ]; then
	emit
	exit 0
fi

G=${B119_ROUTE_GOLDEN:-}
if [ -z "$G" ]; then
	for c in /usr/local/share/B119/B119-route-golden.txt \
	    "$(dirname "$0")/B119-route-golden.txt"; do
		if [ -f "$c" ]; then G=$c; break; fi
	done
fi
[ -n "$G" ] || { echo "B119-ROUTE-GATE FAIL no golden" >&2; exit 1; }

emit >"$T/out" 2>&1
if diff -u "$G" "$T/out" >"$T/diff" 2>&1; then
	echo "B119-ROUTE-GATE PASS"
else
	echo "B119-ROUTE-GATE FAIL (see diff)"
	head -80 "$T/diff"
	exit 1
fi
