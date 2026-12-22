#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# B118 scutil probe: local option and usage error matrix (no configd
# query) diffed exactly against the macOS host golden. Dynamic-store
# values (--get HostName, --dns, --proxy, -r) are machine state and are
# not pinned.
set -u
S=${SCUTIL:-/usr/sbin/scutil}
mode=${1:-check}

T=$(mktemp -d "${TMPDIR:-/tmp}/b118sc.XXXXXX")
trap 'rm -rf "$T"' EXIT

txt() { sed -e 's/[[:space:]]*$//' -e '/^$/d'; }

TO=
if command -v timeout >/dev/null 2>&1; then TO="timeout 30"; fi

run() {
	echo "## scutil $*"
	$TO "$S" "$@" >"$T/o" 2>"$T/e"
	echo "rc=$?"
	echo "[stdout]"
	txt <"$T/o"
	echo "[stderr]"
	txt <"$T/e"
}

emit() {
	run -h
	run --help
	run -Z
	run --get
	run --set
	run --get NoSuchKey
}

if [ "$mode" = gen ]; then
	emit
	exit 0
fi

G=${B118_SCUTIL_GOLDEN:-}
if [ -z "$G" ]; then
	for c in /usr/local/share/B118/B118-scutil-golden.txt \
	    "$(dirname "$0")/B118-scutil-golden.txt"; do
		if [ -f "$c" ]; then G=$c; break; fi
	done
fi
[ -n "$G" ] || { echo "B118-SCUTIL-GATE FAIL no golden" >&2; exit 1; }

emit >"$T/out" 2>&1
if diff -u "$G" "$T/out" >"$T/diff" 2>&1; then
	echo "B118-SCUTIL-GATE PASS"
else
	echo "B118-SCUTIL-GATE FAIL (see diff)"
	head -60 "$T/diff"
	exit 1
fi
