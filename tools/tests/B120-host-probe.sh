#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# B120 host probe: deterministic shapes left unpinned by B117 (usage,
# missing option arguments, -V, invalid type/class): the empty hostname,
# a valid option set with no hostname left, and the option-flag matrix
# that only reaches the usage path. Name lookups are network state and
# are not pinned.
set -u
LC_ALL=C
export LC_ALL
H=${HOST:-/usr/bin/host}
mode=${1:-check}

T=$(mktemp -d "${TMPDIR:-/tmp}/b120host.XXXXXX")
trap 'rm -rf "$T"' EXIT

txt() { sed -e 's/[[:space:]]*$//' -e '/^$/d'; }

run() { # $1 label, rest = args
	l=$1; shift
	echo "## host $l"
	"$H" "$@" >"$T/o" 2>"$T/e" </dev/null
	echo "rc=$?"
	echo "[stdout]"
	txt <"$T/o" | sed "s|^$H:|host:|"
	echo "[stderr]"
	txt <"$T/e" | sed "s|^$H:|host:|"
}

emit() {
	run "''" ''
	run "a..b" a..b
	run ".a" .a
	run "-t A (no host)" -t A
	run "-v -t ANY (no host)" -v -t ANY
	run "-a -t A (no host)" -a -t A
	run "-r -t A (no host)" -r -t A
	run "-C -t A (no host)" -C -t A
	run "-d -t A (no host)" -d -t A
	run "-i -t A (no host)" -i -t A
	run "-l -t A (no host)" -l -t A
	run "-s -t A (no host)" -s -t A
	run "-T -t A (no host)" -T -t A
	run "-w -t A (no host)" -w -t A
	run "-W 0 -t A (no host)" -W 0 -t A
	run "-R 0 -t A (no host)" -R 0 -t A
	run "-N 0 -t A (no host)" -N 0 -t A
	run "-c IN -t A (no host)" -c IN -t A
	run "-t A -c IN (no host)" -t A -c IN
}

if [ "$mode" = gen ]; then
	emit
	exit 0
fi

G=${B120_HOST_GOLDEN:-}
if [ -z "$G" ]; then
	for c in /usr/local/share/B120/B120-host-golden.txt \
	    "$(dirname "$0")/B120-host-golden.txt"; do
		if [ -f "$c" ]; then G=$c; break; fi
	done
fi
[ -n "$G" ] || { echo "B120-HOST-GATE FAIL no golden" >&2; exit 1; }

emit >"$T/out" 2>&1
if diff -u "$G" "$T/out" >"$T/diff" 2>&1; then
	echo "B120-HOST-GATE PASS"
else
	echo "B120-HOST-GATE FAIL (see diff)"
	head -60 "$T/diff"
	exit 1
fi
