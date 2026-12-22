#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# B107 probe - ifconfig listing modifiers parity (-C cloners, -L IPv6
# lifetimes, -X regex filter).
#   host golden: IFCONFIG=/sbin/ifconfig sh B107-ifconfig-probe.sh gen
#   gate:        B107-ifconfig-probe.sh   (IFCONFIG defaults to /usr/sbin/ifconfig)
set -u
LC_ALL=C
export LC_ALL
I=${IFCONFIG:-/usr/sbin/ifconfig}
mode=${1:-check}
tab=$(printf '\t')
T=${TMPDIR:-/tmp}/B107-probe.$$
mkdir -p "$T" || exit 1
trap 'rm -rf "$T"' EXIT

block() {
	awk -v n="$1" -v tab="$tab" '$0 ~ "^" n ": " { p = 1 }
	    p && substr($0, 1, 1) != tab && $0 !~ "^" n ": " { p = 0 } p'
}

check() {
	label=$1
	shift
	if "$@" >"$T/check.out" 2>&1; then
		echo "## check $label: yes"
	else
		echo "## check $label: no"
	fi
}

value() { echo "## value $1: $2"; }

no_match() { ! grep -qE "$2" "$1"; }
yes_match() { grep -qE "$2" "$1"; }

# One line, tokens separated by single spaces, no leading/trailing space.
cloner_line_ok() {
	[ "$(wc -l <"$1")" -eq 1 ] || return 1
	awk 'NR == 1 {
	    if ($0 == "") exit 0
	    if ($0 ~ /^ |  | $/) exit 1
	    n = split($0, t, " ")
	    for (i = 1; i <= n; i++)
		if (t[i] !~ /^[A-Za-z][A-Za-z0-9_.-]*$/) exit 1
	}' "$1"
}

# pltime/vltime appear only on inet6 lines, as the last fields, in order.
lifetime_ok() {
	awk '/pltime/ && $0 !~ /^\tinet6 / { bad = 1 }
	    /pltime/ {
		if ($0 !~ / pltime ([0-9]+|infty) vltime ([0-9]+|infty) $/) bad = 1
		n++
	    }
	    END { exit bad }' "$1"
}

strip_lifetimes() { sed 's/ pltime [^ ]* vltime [^ ]*//' "$1"; }

capture() {
	"$I" -C >"$T/c" 2>&1
	c_rc=$?
	"$I" -C >"$T/c2" 2>&1
	"$I" -C -l >"$T/cl" 2>&1
	"$I" -C inet >"$T/cf" 2>&1
	"$I" -X '^lo0$' -C >"$T/xc" 2>&1
	"$I" -a >"$T/a" 2>&1
	"$I" -a -v >"$T/av" 2>&1
	"$I" -l >"$T/l" 2>&1
	"$I" -u -l >"$T/ul" 2>&1
	"$I" -d -l >"$T/dl" 2>&1
	"$I" -u -l -X '.*' >"$T/ulx" 2>&1
	"$I" -d -l -X '.*' >"$T/dlx" 2>&1
	"$I" -l -X '^lo0$' >"$T/xl" 2>&1
	"$I" -l -X '^(lo0)$' >"$T/xg" 2>&1
	"$I" -l -X '.*' >"$T/xall" 2>&1
	"$I" -X '^lo0$' >"$T/xlo" 2>&1
	"$I" -X '^lo0$' -l >"$T/xlo_l" 2>&1
	"$I" -X '^lo0$' inet >"$T/xlo4" 2>&1
	"$I" -X 'zzznomatch' -l >"$T/xn" 2>&1
	"$I" -X '[' >"$T/xbad" 2>&1
	xbadrc=$?
	"$I" -X '' >"$T/xempty" 2>&1
	xemptyrrc=$?
	"$I" -L -l >"$T/Ll" 2>&1
	"$I" -L lo0 >"$T/Llo" 2>&1
	"$I" lo0 >"$T/lo" 2>&1
	"$I" -v lo0 >"$T/vlo" 2>&1
	"$I" -L -v lo0 >"$T/Lvlo" 2>&1
	"$I" -L -a -v >"$T/Lav" 2>&1
	block lo0 <"$T/a" >"$T/blk"
}

checks() {
	capture

	check c-rc test "$c_rc" -eq 0
	check c-line cloner_line_ok "$T/c"
	check c-deterministic cmp -s "$T/c" "$T/c2"
	check c-nonempty yes_match "$T/c" '[A-Za-z]'
	check c-wins-l cmp -s "$T/c" "$T/cl"
	check c-wins-family cmp -s "$T/c" "$T/cf"
	check c-after-x-consumed cmp -s "$T/xc" "$T/xlo"

	value x-l-lo0 "$(cat "$T/xl")"
	value x-l-group "$(cat "$T/xg")"
	check x-l-all-eq-l cmp -s "$T/xall" "$T/l"
	check x-status-lo0-eq-block cmp -s "$T/xlo" "$T/blk"
	check x-l-after-x-ignored cmp -s "$T/xlo_l" "$T/xlo"
	check x-dedup test 1 -eq "$(grep -c '^lo0:' "$T/xlo")"
	check x-family-inet-no-inet6 no_match "$T/xlo4" "^${tab}inet6 "
	check x-family-inet-yes-inet yes_match "$T/xlo4" "^${tab}inet "
	value x-nomatch "$(cat "$T/xn")"
	check x-u-filter cmp -s "$T/ulx" "$T/ul"
	check x-d-filter cmp -s "$T/dlx" "$T/dl"
	value x-bad "$(cat "$T/xbad")"
	value x-bad-rc "$xbadrc"
	value x-empty "$(cat "$T/xempty")"
	value x-empty-rc "$xemptyrrc"

	check L-l-nochange cmp -s "$T/Ll" "$T/l"
	strip_lifetimes "$T/Llo" >"$T/Llo.s"
	check L-lo0-nochange cmp -s "$T/Llo.s" "$T/lo"
	strip_lifetimes "$T/Lvlo" >"$T/Lvlo.s"
	check L-v-lo0-nochange cmp -s "$T/Lvlo.s" "$T/vlo"
	strip_lifetimes "$T/Lav" >"$T/Lav.s"
	check L-strip-eq-v cmp -s "$T/Lav.s" "$T/av"
	check L-lifetime-wellformed lifetime_ok "$T/Lav"
}

if [ "$mode" = gen ]; then
	checks
	exit 0
fi

G=${B107_GOLDEN:-}
if [ -z "$G" ]; then
	for c in /usr/local/share/B107/B107-ifconfig-golden.txt \
	    "$(dirname "$0")/B107-ifconfig-golden.txt"; do
		if [ -f "$c" ]; then
			G=$c
			break
		fi
	done
fi
if [ -z "$G" ] || [ ! -f "$G" ]; then
	echo "B107-PROBE FAIL: golden not found" >&2
	exit 1
fi

checks >"$T/out.txt"
n=$(grep -c '^## ' "$T/out.txt")
if diff -u "$G" "$T/out.txt" >"$T/diff.txt"; then
	echo "B107-GATE PASS $n/$n"
else
	echo "B107-GATE FAIL (see diff)"
	sed -n '1,80p' "$T/diff.txt"
	exit 1
fi
