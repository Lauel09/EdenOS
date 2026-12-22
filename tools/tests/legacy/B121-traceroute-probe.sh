#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# B121 traceroute probe: the numeric-value and address error paths and
# the no-host usage paths left unpinned by B120 (which pinned the option
# letters the host rejects). Nothing here needs a network answer. The
# loopback output shape is not pinned: the host traceroute is setuid
# root, so its run cannot be reproduced by an unprivileged built binary.
set -u
LC_ALL=C
export LC_ALL
TR=${TRACEROUTE:-/usr/sbin/traceroute}
mode=${1:-check}

T=$(mktemp -d "${TMPDIR:-/tmp}/b121tr.XXXXXX")
trap 'rm -rf "$T"' EXIT

TO=
if command -v timeout >/dev/null 2>&1; then TO="timeout 30"; fi

norm() {
	sed -E \
	    -e 's/[0-9]+\.[0-9]+ ms/T ms/g' \
	    -e 's/[[:space:]]+$//' -e '/^$/d'
}

run() {
	echo "## traceroute $*"
	$TO "$TR" "$@" >"$T/o" 2>"$T/e"
	echo "rc=$?"
	echo "[stdout]"
	norm <"$T/o"
	echo "[stderr]"
	norm <"$T/e"
}

emit() {
	run -m 0 127.0.0.1
	run -m abc 127.0.0.1
	run -q 0 127.0.0.1
	run -q abc 127.0.0.1
	run -w 0 127.0.0.1
	run -w abc 127.0.0.1
	run -p 0 127.0.0.1
	run -p 70000 127.0.0.1
	run -f 0 127.0.0.1
	run -f abc 127.0.0.1
	run -f 65 127.0.0.1
	run -i bogus 127.0.0.1
	run -s bogus 127.0.0.1
	run -t abc 127.0.0.1
	run -P bogus 127.0.0.1
	run -P tcp
	run -n
	run -A
	run -a
}

if [ "$mode" = gen ]; then
	emit
	exit 0
fi

G=${B121_TRACEROUTE_GOLDEN:-}
if [ -z "$G" ]; then
	for c in /usr/local/share/B121/B121-traceroute-golden.txt \
	    "$(dirname "$0")/B121-traceroute-golden.txt"; do
		if [ -f "$c" ]; then G=$c; break; fi
	done
fi
[ -n "$G" ] || { echo "B121-TRACEROUTE-GATE FAIL no golden" >&2; exit 1; }

emit >"$T/out" 2>&1
if diff -u "$G" "$T/out" >"$T/diff" 2>&1; then
	echo "B121-TRACEROUTE-GATE PASS"
else
	echo "B121-TRACEROUTE-GATE FAIL (see diff)"
	head -80 "$T/diff"
	exit 1
fi
