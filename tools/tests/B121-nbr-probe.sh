#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# B121 neighbor probe (arp + ndp): the remaining option shapes that need
# no live neighbor table: arp -i without a host, -S and -x alone, the
# lo0 listing headers with -l and -x (empty table on lo0), and ndp's
# remaining missing-argument / no-mode paths (-A -W -t -x -l, -a -A)
# plus an unknown interface. Destructive ndp modes (-c, -H, -P, -z) are
# not run.
set -u
LC_ALL=C
export LC_ALL
ARP=${ARP:-/usr/sbin/arp}
NDP=${NDP:-/usr/sbin/ndp}
mode=${1:-check}

T=$(mktemp -d "${TMPDIR:-/tmp}/b121nbr.XXXXXX")
trap 'rm -rf "$T"' EXIT

txt() { sed -e 's/[[:space:]]*$//' -e '/^$/d'; }

run() { # $1 = label, $2 = binary, rest = args
	l=$1; b=$2; shift 2
	echo "## $l $*"
	"$b" "$@" >"$T/o" 2>"$T/e" </dev/null
	echo "rc=$?"
	echo "[stdout]"
	txt <"$T/o" | sed "s|^$b:|$l:|"
	echo "[stderr]"
	txt <"$T/e" | sed "s|^$b:|$l:|"
}

emit() {
	run arp "$ARP" -i lo0
	run arp "$ARP" -S
	run arp "$ARP" -x
	run arp "$ARP" -l -a -i lo0
	run arp "$ARP" -x -a -i lo0
	run arp "$ARP" -l -x -a -i lo0
	run ndp "$NDP" -A
	run ndp "$NDP" -W
	run ndp "$NDP" -t
	run ndp "$NDP" -x
	run ndp "$NDP" -l
	run ndp "$NDP" -a -A
	run ndp "$NDP" -I bogus
}

if [ "$mode" = gen ]; then
	emit
	exit 0
fi

G=${B121_NBR_GOLDEN:-}
if [ -z "$G" ]; then
	for c in /usr/local/share/B121/B121-nbr-golden.txt \
	    "$(dirname "$0")/B121-nbr-golden.txt"; do
		if [ -f "$c" ]; then G=$c; break; fi
	done
fi
[ -n "$G" ] || { echo "B121-NBR-GATE FAIL no golden" >&2; exit 1; }

emit >"$T/out" 2>&1
if diff -u "$G" "$T/out" >"$T/diff" 2>&1; then
	echo "B121-NBR-GATE PASS"
else
	echo "B121-NBR-GATE FAIL (see diff)"
	head -80 "$T/diff"
	exit 1
fi
