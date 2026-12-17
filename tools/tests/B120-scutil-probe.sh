#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# B120 scutil probe: the host matrix left unpinned by B118 (option and
# usage errors): --error forms, --nc help, loopback reachability, the
# interactive help and in-memory d.* dictionary commands, read-only
# dynamic-store error replies, and the label skeleton of --dns, --proxy
# and --nwi with addresses, interface names and numeric values masked.
# Nothing here changes machine state. Not gated: the shipped scutil is
# the ravynOS-original SysApps/scutil (Docs/compat/scutil.md).
set -u
LC_ALL=C
export LC_ALL
S=${SCUTIL:-/usr/sbin/scutil}
mode=${1:-check}

T=$(mktemp -d "${TMPDIR:-/tmp}/b120sc.XXXXXX")
trap 'rm -rf "$T"' EXIT

norm() { sed -e 's/[[:space:]]*$//'; }

mask() {
	norm | sed -E \
	    -e 's/([0-9]{1,3}\.){3}[0-9]{1,3}/A/g' \
	    -e 's/([0-9a-fA-F]{0,4}:){2,7}[0-9a-fA-F]{0,4}(%[A-Za-z0-9]+)?/A6/g' \
	    -e 's/0x[0-9a-fA-F]+/0xN/g' \
	    -e 's/(^|[^A-Za-z0-9])(en|lo|utun|bridge|awdl|llw|anpi|gif|stf|p2p|ap|vmenet|vmnet|XHC|thunderbolt)[0-9]+/\1IF/g' \
	    -e 's/ \([^)]*\)$//' \
	    -e 's/^(resolver )#[0-9]+/\1#N/' \
	    -e 's/^(AllowNewInterfaces is) (on|off)$/\1 V/' \
	    -e 's/^([[:space:]]*(order|timeout)[[:space:]]*):.*/\1: N/'
}

labels() {
	mask | sed -E 's/^([[:space:]]*[^:]+[^[:space:]])([[:space:]]*):.*/\1 :/'
}

run() { # $1 label, rest = args
	l=$1; shift
	echo "## scutil $l"
	"$S" "$@" >"$T/o" 2>"$T/e" </dev/null
	echo "rc=$?"
	echo "[stdout]"
	mask <"$T/o"
	echo "[stderr]"
	mask <"$T/e"
}

stdin_run() { # $1 label, $2 stdin text
	echo "## scutil $1"
	printf '%s' "$2" | "$S" >"$T/o" 2>"$T/e"
	echo "rc=$?"
	echo "[stdout]"
	mask <"$T/o"
	echo "[stderr]"
	mask <"$T/e"
}

emit() {
	run "--error 0" --error 0
	run "--error 1" --error 1
	run "--error abc" --error abc
	run "--error" --error
	run "--set NoSuchPrefXYZ value" --set NoSuchPrefXYZ value
	run "--get missing file" --get /no/such/file.plist SomePath SomeKey
	run "--allow-new-interfaces" --allow-new-interfaces
	run "--nc help" --nc help
	run "-r 127.0.0.1" -r 127.0.0.1
	run "-r 127.0.0.1 127.0.0.1" -r 127.0.0.1 127.0.0.1
	echo "## scutil --dns (labels)"
	"$S" --dns 2>&1 | labels
	echo "## scutil --proxy (labels)"
	"$S" --proxy 2>&1 | labels
	echo "## scutil --nwi (labels)"
	"$S" --nwi 2>&1 | labels
	stdin_run "interactive d.*" 'help
d.show
d.add foo bar
d.init
d.show
d.add k1 v1
d.add k2 * a b
d.add k3 # 42
d.add k4 ? true
d.add k5 % 0a0b
d.show
d.remove k1
d.show
d.remove nosuch
quit
'
	stdin_run "interactive store errors" 'show
get
show Bogus:/Key
get Bogus:/Key
list /NoSuchXYZ/
n.list /NoSuchXYZ/
notify
n.add
n.remove
add
remove
set
quit
'
}

if [ "$mode" = gen ]; then
	emit
	exit 0
fi

G=${B120_SCUTIL_GOLDEN:-}
if [ -z "$G" ]; then
	for c in /usr/local/share/B120/B120-scutil-golden.txt \
	    "$(dirname "$0")/B120-scutil-golden.txt"; do
		if [ -f "$c" ]; then G=$c; break; fi
	done
fi
[ -n "$G" ] || { echo "B120-SCUTIL-GATE FAIL no golden" >&2; exit 1; }

emit >"$T/out" 2>&1
if diff -u "$G" "$T/out" >"$T/diff" 2>&1; then
	echo "B120-SCUTIL-GATE PASS"
else
	echo "B120-SCUTIL-GATE FAIL (see diff)"
	head -60 "$T/diff"
	exit 1
fi
