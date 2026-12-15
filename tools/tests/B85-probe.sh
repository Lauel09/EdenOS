#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# B85 probe - ifconfig listing/report parity vs the macOS host golden.
#   host: IFCONFIG=/sbin/ifconfig sh B85-probe.sh gen > B85-golden.txt
#   guest gate: B85-probe.sh  (IFCONFIG defaults to /usr/sbin/ifconfig)
set -u
I=${IFCONFIG:-/usr/sbin/ifconfig}
mode=${1:-check}
tab=$(printf '\t')
T=${TMPDIR:-/tmp}/B85-probe.$$
mkdir -p "$T" || exit 1
trap 'rm -rf "$T"' EXIT

# getopt(3) prefixes its message with argv[0]; both sides run ifconfig by path.
norm() { sed 's|^[^ ]*/ifconfig:|ifconfig:|'; }

run() {
	echo "## $*"
	"$I" "$@" >"$T/o" 2>&1
	rc=$?
	norm <"$T/o"
	echo "## rc=$rc"
}

block() {
	awk -v n="$1" -v tab="$tab" '$0 ~ "^" n ": " { p = 1 }
	    p && substr($0, 1, 1) != tab && $0 !~ "^" n ": " { p = 0 } p'
}

check() {
	label=$1
	shift
	if "$@" >"$T/c" 2>&1; then
		echo "## check $label: yes"
	else
		echo "## check $label: no"
		sed -n '1,8p' "$T/c" | sed 's/^/  /' >&2
	fi
}

value() { echo "## check $1: $2"; }

cmp_q() {
	cmp -s "$1" "$2" && return 0
	diff -u "$1" "$2" | sed -n '1,10p'
	return 1
}

all_match() { ! grep -vE "$2" "$1" | grep -q .; }

headers_match() { ! grep -v "^$tab" "$1" | grep -vE "$2" | grep -q .; }

field_lines_match() { ! grep -E "$2" "$1" | grep -vE "$3" | grep -q .; }

names_a() { awk -F: '/^[^ \t]/ { print $1 }' "$1" | sort; }
names_l() { tr ' ' '\n' <"$1" | grep . | sort; }

cmp_names() {
	names_a "$1" >"$T/n1"
	names_l "$2" >"$T/n2"
	cmp_q "$T/n1" "$T/n2"
}

no_shared() {
	names_l "$1" >"$T/n1"
	names_l "$2" >"$T/n2"
	! comm -12 "$T/n1" "$T/n2" | grep -q .
}

partition() {
	names_a "$1" >"$T/n0"
	names_a "$2" >"$T/n1"
	names_a "$3" >"$T/n2"
	sort "$T/n1" "$T/n2" >"$T/n3"
	cmp_q "$T/n0" "$T/n3"
}

no_match() { ! grep -qE "$2" "$1"; }
yes_match() { grep -qE "$2" "$1"; }

capture() {
	"$I" -a >"$T/a" 2>&1
	"$I" >"$T/noarg" 2>&1
	"$I" -l >"$T/l" 2>&1
	"$I" -a -u >"$T/au" 2>&1
	"$I" -a -d >"$T/ad" 2>&1
	"$I" -l -u >"$T/lu" 2>&1
	"$I" -l -d >"$T/ld" 2>&1
	"$I" -a inet >"$T/ai4" 2>&1
	"$I" -a inet6 >"$T/ai6" 2>&1
	"$I" -a link >"$T/alink" 2>&1
	"$I" lo0 >"$T/lo0" 2>&1
	"$I" lo0 inet >"$T/lo0i4" 2>&1
	"$I" lo0 inet6 >"$T/lo0i6" 2>&1
}

checks() {
	capture
	check noarg-eq-a cmp_q "$T/noarg" "$T/a"
	block lo0 <"$T/a" >"$T/blk"
	check a-lo0-eq-lo0 cmp_q "$T/blk" "$T/lo0"
	block lo0 <"$T/ai6" >"$T/blk"
	check a-inet6-lo0-eq-lo0-inet6 cmp_q "$T/blk" "$T/lo0i6"
	block lo0 <"$T/ai4" >"$T/blk"
	check a-inet-lo0-eq-lo0-inet cmp_q "$T/blk" "$T/lo0i4"
	check l-eq-a-names cmp_names "$T/a" "$T/l"
	check lu-eq-au-names cmp_names "$T/au" "$T/lu"
	check ld-eq-ad-names cmp_names "$T/ad" "$T/ld"
	check u-d-disjoint no_shared "$T/lu" "$T/ld"
	check a-u-d-partition partition "$T/a" "$T/au" "$T/ad"
	check a-inet-no-inet6 no_match "$T/ai4" '^[[:space:]]+inet6 '
	check a-inet-no-nd6 no_match "$T/ai4" '^[[:space:]]+nd6 '
	check a-inet6-no-inet no_match "$T/ai6" '^[[:space:]]+inet '
	check a-inet6-keeps-nd6 yes_match "$T/ai6" '^[[:space:]]+nd6 options'
	check a-link-no-addr no_match "$T/alink" '^[[:space:]]+(inet|inet6|nd6)'
	check lo0-in-l yes_match "$T/l" '(^| )lo0( |$)'
	check headers-well-formed headers_match "$T/a" \
	    '^[[:alnum:]_.-]+: flags=[0-9a-f]+<[A-Z,]*>( metric [0-9]+)? mtu [0-9]+$'
	check inet-lines-well-formed field_lines_match "$T/a" "$tab"inet' ' \
	    "$tab"inet' [0-9]+\.[0-9]+\.[0-9]+\.[0-9]+ netmask 0x[0-9a-f]+( broadcast [0-9]+\.[0-9]+\.[0-9]+\.[0-9]+)?$'
	check inet6-lines-well-formed field_lines_match "$T/a" "$tab"inet6' ' \
	    "$tab"inet6' [^ ]+ prefixlen [0-9]+ (.* )?$'
	"$I" -a >/dev/null 2>&1
	value a-rc $?
	"$I" -l >/dev/null 2>&1
	value l-rc $?
	"$I" -a -u >/dev/null 2>&1
	value au-rc $?
	"$I" -a -d >/dev/null 2>&1
	value ad-rc $?
}

emit() {
	run lo0
	run lo0 inet
	run lo0 inet6
	run bogus0
	run -a bogus0
	run -z
	checks
}

if [ "$mode" = gen ]; then
	emit
	exit 0
fi

G=${B85_GOLDEN:-}
if [ -z "$G" ]; then
	for c in /usr/local/share/B85/B85-golden.txt "$(dirname "$0")/B85-golden.txt"; do
		if [ -f "$c" ]; then
			G=$c
			break
		fi
	done
fi
if [ -z "$G" ] || [ ! -f "$G" ]; then
	echo "B85-PROBE FAIL: golden not found" >&2
	exit 1
fi

emit >"$T/out.txt"
n=$(grep -c '^## ' "$T/out.txt")
if diff -u "$G" "$T/out.txt" >"$T/diff.txt"; then
	echo "B85-GATE PASS $n/$n"
else
	echo "B85-GATE FAIL (see diff)"
	sed -n '1,80p' "$T/diff.txt"
	exit 1
fi
