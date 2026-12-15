#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# B76 probe - ifconfig lo0 report shape vs the macOS host golden.
#   host: IFCONFIG=/sbin/ifconfig sh B76-probe.sh gen > B76-golden.txt
#   guest gate: B76-probe.sh  (IFCONFIG defaults to /usr/sbin/ifconfig)
set -u
I=${IFCONFIG:-/usr/sbin/ifconfig}
mode=${1:-check}

run() { echo "## $*"; "$I" "$@" 2>&1; echo "## rc=$?"; }

emit() {
	run lo0
	run bogus0
}

if [ "$mode" = gen ]; then
	emit
	exit 0
fi

G=${B76_GOLDEN:-}
if [ -z "$G" ]; then
	for c in /usr/local/share/B76/B76-golden.txt "$(dirname "$0")/B76-golden.txt"; do
		if [ -f "$c" ]; then G=$c; break; fi
	done
fi
if [ -z "$G" ] || [ ! -f "$G" ]; then
	echo "B76-PROBE FAIL: golden not found" >&2
	exit 1
fi

T=${TMPDIR:-/tmp}/B76-probe.$$
mkdir -p "$T" || exit 1
trap 'rm -rf "$T"' EXIT

emit > "$T/out.txt"
n=$(grep -c '^## rc=' "$T/out.txt")
if diff -u "$G" "$T/out.txt" > "$T/diff.txt"; then
	echo "B76-GATE PASS $n/$n"
else
	echo "B76-GATE FAIL (see diff)"
	sed -n '1,80p' "$T/diff.txt"
	exit 1
fi
