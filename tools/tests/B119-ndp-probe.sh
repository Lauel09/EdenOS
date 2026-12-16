#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# B119 ndp probe: sections and error paths beyond B118's option matrix.
# -I/-i are pinned with interface names and kernel counters normalized;
# -p is filtered to the lo0 entry with flags and lifetimes normalized.
# The -a neighbor table itself stays B95's (live entries are machine state).
set -u
LC_ALL=C
export LC_ALL
N=${NDP:-/usr/sbin/ndp}
mode=${1:-check}

T=$(mktemp -d "${TMPDIR:-/tmp}/b119ndp.XXXXXX")
trap 'rm -rf "$T"' EXIT

txt() { sed -e 's/[[:space:]]*$//' -e '/^$/d'; }

norm() {
	sed -E \
	    -e 's/linkmtu=[0-9]+/linkmtu=N/' \
	    -e 's/curhlim=[0-9]+/curhlim=N/' \
	    -e 's/basereachable=[^,]+/basereachable=T/' \
	    -e 's/, reachable=[^,]+/, reachable=T/' \
	    -e 's/retrans=[^,]+/retrans=T/' \
	    -e 's/^Flags: .*/Flags: F/' \
	    -e 's/^ND default interface = .*/ND default interface = IF/' \
	    -e 's/^No default interface\.$/ND default interface = IF/' \
	    -e 's/^set: cannot configure a new entry$/kernel: lookup outcome/' \
	    -e 's/^delete: cannot delete non-NDP entry$/kernel: lookup outcome/' \
	    -e '/^writing to routing socket: /d' \
	    -e 's/^2001:db8::1: .*$/kernel: lookup outcome/' \
	    -e 's/^flags=.*/flags=F/' \
	    -e 's/vltime=[^,]+/vltime=T/' \
	    -e 's/pltime=[^,]+/pltime=T/' \
	    -e 's/expire=[^,]+/expire=T/' \
	    -e 's/ref=[0-9]+/ref=N/'
}

run() {
	echo "## ndp $*"
	"$N" "$@" >"$T/o" 2>"$T/e"
	echo "rc=$?"
	echo "[stdout]"
	txt <"$T/o" | sed "s|^$N:|ndp:|" | norm
	echo "[stderr]"
	txt <"$T/e" | sed "s|^$N:|ndp:|" | norm
}

pref_section() {
	echo "## ndp -p (lo0 entry)"
	"$N" -p >"$T/p" 2>"$T/pe"
	echo "rc=$?"
	awk '/^[^ ]/ { keep = ($0 ~ /%lo0/) } keep' "$T/p" | norm
	txt <"$T/pe" | norm
}

emit() {
	run -I
	run -i lo0
	run -i bogus
	run -I bogus
	run -f /nonexistent
	run -f /dev/null
	run -s 2001:db8::1
	run -s 2001:db8::1 bogus
	run -s nosuch.invalid 1:2:3:4:5:6
	run -d 2001:db8::1
	run -d nosuch.invalid
	pref_section
}

if [ "$mode" = gen ]; then
	emit
	exit 0
fi

G=${B119_NDP_GOLDEN:-}
if [ -z "$G" ]; then
	for c in /usr/local/share/B119/B119-ndp-golden.txt \
	    "$(dirname "$0")/B119-ndp-golden.txt"; do
		if [ -f "$c" ]; then G=$c; break; fi
	done
fi
[ -n "$G" ] || { echo "B119-NDP-GATE FAIL no golden" >&2; exit 1; }

emit >"$T/out" 2>&1
if diff -u "$G" "$T/out" >"$T/diff" 2>&1; then
	echo "B119-NDP-GATE PASS"
else
	echo "B119-NDP-GATE FAIL (see diff)"
	head -80 "$T/diff"
	exit 1
fi
