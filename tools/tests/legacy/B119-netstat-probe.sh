#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# B119 netstat probe: sections and error paths beyond B112/B114/B117/B118.
# -S is pinned with the clock and the kernel lqm/availability values
# normalized; live tables and counters are machine state and not pinned.
set -u
LC_ALL=C
export LC_ALL
N=${NETSTAT:-/usr/sbin/netstat}
mode=${1:-check}

T=$(mktemp -d "${TMPDIR:-/tmp}/b119ns.XXXXXX")
trap 'rm -rf "$T"' EXIT

txt() { sed -e 's/[[:space:]]*$//' -e '/^$/d'; }

norm() {
	sed -E \
	    -e 's/^([a-z0-9]+): [0-9]{2}:[0-9]{2}:[0-9]{2}$/\1: TIME/' \
	    -e 's/lqm: "[^"]*"/lqm: "X"/' \
	    -e 's/availability: "[^"]*"/availability: "X"/'
}

run() {
	echo "## netstat $*"
	"$N" "$@" >"$T/o" 2>"$T/e"
	echo "rc=$?"
	echo "[stdout]"
	txt <"$T/o" | sed "s|^$N:|netstat:|" | norm
	echo "[stderr]"
	txt <"$T/e" | sed "s|^$N:|netstat:|" | norm
}

emit() {
	run -Z
	run -p bogus -s
	run -s -p bogus
	run -f bogus -s
	run -R -I lo0
	run -S -I lo0
	run -w
}

if [ "$mode" = gen ]; then
	emit
	exit 0
fi

G=${B119_NETSTAT_GOLDEN:-}
if [ -z "$G" ]; then
	for c in /usr/local/share/B119/B119-netstat-golden.txt \
	    "$(dirname "$0")/B119-netstat-golden.txt"; do
		if [ -f "$c" ]; then G=$c; break; fi
	done
fi
[ -n "$G" ] || { echo "B119-NETSTAT-GATE FAIL no golden" >&2; exit 1; }

emit >"$T/out" 2>&1
if diff -u "$G" "$T/out" >"$T/diff" 2>&1; then
	echo "B119-NETSTAT-GATE PASS"
else
	echo "B119-NETSTAT-GATE FAIL (see diff)"
	head -80 "$T/diff"
	exit 1
fi
