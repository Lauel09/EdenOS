#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# B81 route probe - route get / errors vs the macOS host golden.
#   host: ROUTE=/sbin/route sh B81-route-probe.sh gen > B81-route-golden.txt
#   guest gate: B81-route-probe.sh  (ROUTE defaults to /sbin/route)
#
# Flags and metric values are runtime data: flags lists are reduced to
# <FLAGS> and every digit in the metrics row to 9, which keeps the exact
# column widths while ignoring values. See Docs/compat/B81.md.
set -u
R=${ROUTE:-/sbin/route}
mode=${1:-check}

norm() {
	awk '
	/^      flags: </ { sub(/<[^>]*>/, "<FLAGS>") }
	/^ +[0-9]/ { gsub(/[0-9]/, "9") }
	{ print }
	'
}

run() {
	printf '## route %s\n' "$*"
	out=$("$R" "$@" 2>&1)
	rc=$?
	printf '%s\n' "$out" | norm
	printf '## rc=%d\n' "$rc"
}

emit() {
	run -n get 127.0.0.1
	run -n get -inet6 ::1
	run -n get ::1
	run -n foo
	run -n get -bogus 127.0.0.1
	run -n get -inet6 bogus::1
	run
}

if [ "$mode" = gen ]; then
	emit
	exit 0
fi

G=${B81_GOLDEN:-}
if [ -z "$G" ]; then
	for c in /usr/local/share/B81/B81-route-golden.txt \
	    "$(dirname "$0")/B81-route-golden.txt"; do
		if [ -f "$c" ]; then G=$c; break; fi
	done
fi
if [ -z "$G" ] || [ ! -f "$G" ]; then
	echo "B81-ROUTE-PROBE FAIL: golden not found" >&2
	exit 1
fi

T=${TMPDIR:-/tmp}/B81-route-probe.$$
mkdir -p "$T" || exit 1
trap 'rm -rf "$T"' EXIT

emit > "$T/out.txt"
n=$(grep -c '^## rc=' "$T/out.txt")
if diff -u "$G" "$T/out.txt" > "$T/diff.txt"; then
	echo "B81-ROUTE-GATE PASS $n/$n"
else
	echo "B81-ROUTE-GATE FAIL (see diff)"
	sed -n '1,80p' "$T/diff.txt"
	exit 1
fi
