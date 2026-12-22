#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# B121 scutil probe: gates the command set the shipped scutil actually
# implements (--dns, --get/--set, --show, --list, usage). It is a
# property gate, not a host-golden diff: the shipped tool is the
# ravynOS-original SysApps/scutil, whose command set and messages are
# much smaller than the macOS scutil's (Docs/compat/scutil.md).
set -u
LC_ALL=C
export LC_ALL
S=${SCUTIL:-/usr/sbin/scutil}

T=$(mktemp -d "${TMPDIR:-/tmp}/b121sc.XXXXXX")
trap 'rm -rf "$T"' EXIT

fail=0
check() { # $1 label, $2 yes/no
	if [ "$2" = yes ]; then
		echo "## check $1: yes"
	else
		echo "## check $1: no"
		fail=1
	fi
}

usage_text() {
	sed "s|$S|scutil|g" "$1"
}

# no arguments: usage on stderr, rc 1
"$S" >"$T/o1" 2>"$T/e1"; rc1=$?
check noargs-rc "$([ "$rc1" -eq 1 ] && echo yes || echo no)"
usage_text "$T/e1" >"$T/e1n"
cat >"$T/u" <<'EOF'
usage: scutil --dns
       scutil --get ComputerName|HostName|LocalHostName
       scutil --set ComputerName|HostName|LocalHostName [newval]
       scutil --show dynamic-store-key
       scutil --list [regex-pattern]
EOF
check noargs-usage "$(cmp -s "$T/u" "$T/e1n" && echo yes || echo no)"

missing() { # $1 label, rest = args
	l=$1; shift
	"$S" "$@" >"$T/o" 2>"$T/e" </dev/null
	rc=$?
	check "$l-rc" "$([ "$rc" -eq 1 ] && echo yes || echo no)"
	check "$l-requires-argument" "$(grep -q 'requires an argument' "$T/e" && echo yes || echo no)"
	check "$l-usage" "$(grep -q 'usage: .*scutil' "$T/e" && echo yes || echo no)"
}

missing get --get
missing set --set
missing show --show

"$S" --list xyz >"$T/o" 2>"$T/e" </dev/null; rc=$?
# --list/--show output depends on whether configd is reachable (running in
# the guest, absent on the host); only their argument errors above are gated.

"$S" --get bogus >"$T/o" 2>"$T/e" </dev/null; rc=$?
check get-bogus-rc "$([ "$rc" -eq 1 ] && echo yes || echo no)"
check get-bogus-msg "$(grep -qx 'scutil: unsupported preference bogus' "$T/e" && echo yes || echo no)"

"$S" --set bogus value >"$T/o" 2>"$T/e" </dev/null; rc=$?
check set-bogus-rc "$([ "$rc" -eq 1 ] && echo yes || echo no)"
check set-bogus-msg "$(grep -qx 'scutil: unsupported preference bogus' "$T/e" && echo yes || echo no)"

"$S" --dns >"$T/o" 2>"$T/e" </dev/null; rc=$?
if [ "$rc" -eq 0 ]; then
	check dns-rc yes
	check dns-shape "$(grep -q '^DNS configuration' "$T/o" && echo yes || echo no)"
else
	check dns-rc "$([ "$rc" -eq 1 ] && echo yes || echo no)"
	check dns-shape "$(grep -qx 'No DNS configuration available' "$T/o" && echo yes || echo no)"
fi

if [ "$fail" -eq 0 ]; then
	echo "B121-SCUTIL-GATE PASS"
else
	echo "B121-SCUTIL-GATE FAIL"
	exit 1
fi
