#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# B122 route probe: read-only monitor shapes (no routing-table change).
set -u
LC_ALL=C
export LC_ALL
R=${ROUTE:-/usr/sbin/route}
mode=${1:-check}

T=$(mktemp -d "${TMPDIR:-/tmp}/b122rt.XXXXXX")
trap 'rm -rf "$T"' EXIT

TO=
if command -v timeout >/dev/null 2>&1; then TO="timeout 10"; fi

norm() {
	sed -e "s|^$R: |route: |" -e 's/[[:space:]]*$//'
}

run() {
	echo "## route $*"
	$TO "$R" "$@" >"$T/o" 2>"$T/e"
	echo "rc=$?"
	echo "[stdout]"
	norm <"$T/o"
	echo "[stderr]"
	norm <"$T/e"
}

# monitor blocks forever: report whether it is still blocked after a
# bounded wait and whether it printed anything.
monitor_shape() {
	echo "## route monitor (blocking shape)"
	"$R" monitor </dev/null >"$T/mo" 2>"$T/me" &
	pid=$!
	sleep 1
	if kill -0 "$pid" 2>/dev/null; then
		echo "blocked after 1s"
		kill "$pid" 2>/dev/null
		wait "$pid" 2>/dev/null
	else
		wait "$pid"
		echo "exited rc=$?"
	fi
	echo "[stdout]"
	norm <"$T/mo"
	echo "[stderr]"
	norm <"$T/me"
}

emit() {
	run monitor foo
	run monitor -inet
	run -n monitor -inet6
	monitor_shape
}

if [ "$mode" = gen ]; then
	emit
	exit 0
fi

G=${B122_ROUTE_GOLDEN:-}
if [ -z "$G" ]; then
	for c in /usr/local/share/B122/B122-route-golden.txt \
	    "$(dirname "$0")/B122-route-golden.txt"; do
		if [ -f "$c" ]; then G=$c; break; fi
	done
fi
[ -n "$G" ] || { echo "B122-ROUTE-GATE FAIL no golden" >&2; exit 1; }

emit >"$T/out" 2>&1
if diff -u "$G" "$T/out" >"$T/diff" 2>&1; then
	echo "B122-ROUTE-GATE PASS"
else
	echo "B122-ROUTE-GATE FAIL (see diff)"
	head -80 "$T/diff"
	exit 1
fi
