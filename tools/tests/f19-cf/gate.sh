#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# f19 gate: run each stock-SDK probe; stdout must equal the committed host
# golden, stderr is diagnostics and is echoed, never diffed.
set -u
tmp=${TMPDIR:-/tmp}/f19-gate.$$
mkdir -p "$tmp" || exit 1
trap 'rm -rf "$tmp"' EXIT
fail=0
run() {
	name=$1 bin=$2 golden=$3 rc=0
	"$bin" > "$tmp/$name.out" 2> "$tmp/$name.err" || rc=$?
	sed -n '1,20p' "$tmp/$name.err"
	if [ "$rc" -ne 0 ]; then
		echo "F19 $name FAIL exit=$rc"
		sed -n '1,20p' "$tmp/$name.out"
		fail=1
		return
	fi
	if diff -u "$golden" "$tmp/$name.out" > "$tmp/$name.diff"; then
		echo "F19 $name PASS"
	else
		echo "F19 $name FAIL"
		sed -n '1,20p' "$tmp/$name.diff"
		fail=1
	fi
}
run classes /usr/local/bin/f19-cf-classes /usr/local/share/f19/classes.host.txt
run xpc /usr/local/bin/f19-xpc-ownership /usr/local/share/f19/xpcdata.host.txt
run hyph /usr/local/bin/f19-hyph /usr/local/share/f19/hyph.host.txt
if [ "$fail" -eq 0 ]; then
	echo "F19-GATE PASS"
else
	echo "F19-GATE FAIL"
fi
exit "$fail"
