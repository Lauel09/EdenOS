#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -u
D=${DSCACHEUTIL:-dscacheutil}
mode=${1:-check}

run() { echo "## $*"; "$D" "$@" 2>&1; echo "## rc=$?"; }

emit() {
	run -h
	run -q host -a name localhost
	run -q host -a name broadcasthost
	run -q host -a name no-such-name.invalid
}

if [ "$mode" = gen ]; then
	emit
	exit 0
fi

G=${B74_GOLDEN:-}
if [ -z "$G" ]; then
	for c in /usr/local/share/B74/B74-golden.txt "$(dirname "$0")/B74-golden.txt"; do
		if [ -f "$c" ]; then G=$c; break; fi
	done
fi
if [ -z "$G" ] || [ ! -f "$G" ]; then
	echo "B74-PROBE FAIL: golden not found" >&2
	exit 1
fi

T=${TMPDIR:-/tmp}/B74-probe.$$
mkdir -p "$T" || exit 1
trap 'rm -rf "$T"' EXIT

emit > "$T/out.txt"
n=$(grep -c '^## rc=' "$T/out.txt")
if diff -u "$G" "$T/out.txt" > "$T/diff.txt"; then
	echo "B74-GATE PASS $n/$n"
else
	echo "B74-GATE FAIL (see diff)"
	sed -n '1,80p' "$T/diff.txt"
	exit 1
fi
