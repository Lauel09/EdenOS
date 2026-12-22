#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# B120 route probe: read-only get paths and keyword errors left unpinned
# by B118 (error matrix) and B119 (loopback get). Kernel metrics are
# machine state and normalized; route destinations, interfaces and
# flags are pinned. Nothing here alters the routing table.
set -u
LC_ALL=C
export LC_ALL
R=${ROUTE:-/sbin/route}
mode=${1:-check}

T=$(mktemp -d "${TMPDIR:-/tmp}/b120rt.XXXXXX")
trap 'rm -rf "$T"' EXIT

norm() {
	sed -E \
	    -e 's/^ +[0-9]+ +[0-9]+ +[0-9]+ +[0-9]+ +[0-9]+ +[0-9]+ +[0-9]+ +[0-9]+ *$/ METRICS/' \
	    -e 's/[[:space:]]+$//' -e '/^$/d'
}

run() {
	echo "## route $*"
	"$R" "$@" >"$T/o" 2>"$T/e" </dev/null
	echo "rc=$?"
	echo "[stdout]"
	norm <"$T/o" | sed "s|^$R:|route:|"
	echo "[stderr]"
	norm <"$T/e" | sed "s|^$R:|route:|"
}

emit() {
	run -n get localhost
	run -n get -inet6 ::1
	run -n get -ifscope lo0 127.0.0.1
	run -n get 127.0.0.1 extra
	run -n get
	run -n get -prefixlen abc 127.0.0.1
	run -n get -prefixlen -1 127.0.0.1
	run -n get ::1 -prefixlen 129
	run -n show -inet
	run -n
}

if [ "$mode" = gen ]; then
	emit
	exit 0
fi

G=${B120_ROUTE_GOLDEN:-}
if [ -z "$G" ]; then
	for c in /usr/local/share/B120/B120-route-golden.txt \
	    "$(dirname "$0")/B120-route-golden.txt"; do
		if [ -f "$c" ]; then G=$c; break; fi
	done
fi
[ -n "$G" ] || { echo "B120-ROUTE-GATE FAIL no golden" >&2; exit 1; }

emit >"$T/out" 2>&1
if diff -u "$G" "$T/out" >"$T/diff" 2>&1; then
	echo "B120-ROUTE-GATE PASS"
else
	echo "B120-ROUTE-GATE FAIL (see diff)"
	head -80 "$T/diff"
	exit 1
fi
