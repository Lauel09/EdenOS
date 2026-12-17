#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# B121 route probe: read-only get/show corners and keyword errors left
# unpinned by B118-B120: usage with no command, a bad -t keyword, show
# with an address family, an extra address family on get, a no-address
# get, a bad -ifscope, and the -q/-d/-v get shapes with the kernel
# metrics block and the -v routing-socket report normalized. Nothing
# here alters the routing table.
set -u
LC_ALL=C
export LC_ALL
R=${ROUTE:-/sbin/route}
mode=${1:-check}

T=$(mktemp -d "${TMPDIR:-/tmp}/b121rt.XXXXXX")
trap 'rm -rf "$T"' EXIT

norm() {
	sed -E \
	    -e 's/len [0-9]+, pid: [0-9]+, seq [0-9]+/len L, pid: P, seq S/' \
	    -e 's/index: [0-9]+/index: X/' \
	    -e '/^ recvpipe/!{ /^ *[0-9]+ +[0-9]+ +[0-9]+/d; }' \
	    -e 's/[[:space:]]+$//' -e '/^$/d'
}

run() {
	echo "## route $*"
	"$R" "$@" >"$T/o" 2>"$T/e"
	echo "rc=$?"
	echo "[stdout]"
	norm <"$T/o"
	echo "[stderr]"
	norm <"$T/e"
}

emit() {
	run
	run -n
	run -t 0 get 127.0.0.1
	run -n show -inet6
	run -n get 2001:db8::1
	run -n get -inet6 127.0.0.1
	run -n get -ifscope bogus 127.0.0.1
	run -n get
	run -n get -host 127.0.0.1
	run -q get 127.0.0.1
	run -d get 127.0.0.1
	run -v get 127.0.0.1
}

if [ "$mode" = gen ]; then
	emit
	exit 0
fi

G=${B121_ROUTE_GOLDEN:-}
if [ -z "$G" ]; then
	for c in /usr/local/share/B121/B121-route-golden.txt \
	    "$(dirname "$0")/B121-route-golden.txt"; do
		if [ -f "$c" ]; then G=$c; break; fi
	done
fi
[ -n "$G" ] || { echo "B121-ROUTE-GATE FAIL no golden" >&2; exit 1; }

emit >"$T/out" 2>&1
if diff -u "$G" "$T/out" >"$T/diff" 2>&1; then
	echo "B121-ROUTE-GATE PASS"
else
	echo "B121-ROUTE-GATE FAIL (see diff)"
	head -80 "$T/diff"
	exit 1
fi
