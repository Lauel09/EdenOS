#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -u
N=${NETSTAT:-/usr/sbin/netstat}
HOLD=${B112_HOLD:-/usr/local/bin/B103-hold}
mode=${1:-check}

T=$(mktemp -d "${TMPDIR:-/tmp}/b112.XXXXXX")
HOLDPID=
cleanup() {
	if [ -n "$HOLDPID" ]; then
		kill "$HOLDPID" 2>/dev/null
		wait "$HOLDPID" 2>/dev/null
	fi
	rm -rf "$T"
}
trap cleanup EXIT

if [ -x "$HOLD" ]; then
	"$HOLD" "$T/hold.sock" >"$T/hold.log" 2>&1 &
	HOLDPID=$!
	i=0
	while [ ! -f "$T/hold.sock.ready" ] && [ $i -lt 50 ]; do
		sleep 0.1
		i=$((i + 1))
	done
fi

norm() {
	sed -E 's/[0-9]+/N/g'
}

normcols() {
	awk '{
		n = length($0); s = ""
		for (i = 1; i <= NF; i++) {
			t = $i
			gsub(/[0-9]+/, "N", t)
			s = s (i > 1 ? " " : "") t
		}
		print n (s == "" ? "" : " " s)
	}'
}

emit() {
	run() {
		tag=$1
		shift
		echo "## [$tag]"
		"$@" >"$T/o" 2>&1
		echo "## rc=$?"
		if [ "$tag" = "-ibI lo0" ]; then
			normcols <"$T/o"
		else
			norm <"$T/o"
		fi
	}
	run "-ibI lo0" "$N" -ibI lo0
	run "-L" "$N" -L
	run "-L -f unix" "$N" -L -f unix
	run "-L -u" "$N" -L -u
	run "-aL -f unix" "$N" -aL -f unix
	echo "## [-aL -p tcp]"
	"$N" -aL -p tcp >"$T/o" 2>&1
	echo "## rc=$?"
	{
		sed -n '1,2p' "$T/o"
		grep -E '\.2799[12] ' "$T/o"
	} | norm
	echo "## fixed rows=$(grep -cE '\.2799[12] ' "$T/o")"
}

if [ "$mode" = gen ]; then
	emit
	exit 0
fi

G=${B112_NETSTAT_GOLDEN:-}
if [ -z "$G" ]; then
	for c in /usr/local/share/B112/B112-netstat-golden.txt \
	    "$(dirname "$0")/B112-netstat-golden.txt"; do
		if [ -f "$c" ]; then
			G=$c
			break
		fi
	done
fi
[ -n "$G" ] || { echo "B112-NETSTAT-GATE FAIL no golden" >&2; exit 1; }

emit >"$T/out" 2>&1

if [ "$mode" = exact ]; then
	if diff -u "$G" "$T/out" >"$T/diff" 2>&1; then
		echo "B112-NETSTAT-GATE PASS"
	else
		echo "B112-NETSTAT-GATE FAIL (see diff)"
		head -60 "$T/diff"
		exit 1
	fi
	exit 0
fi

awk '
function sec(line) {
	sub(/^## \[/, "", line)
	sub(/\]$/, "", line)
	return line
}
FNR == NR {
	if ($0 ~ /^## \[/) { cur = sec($0); order[++ns] = cur; next }
	if (cur != "") gold[cur, ++gn[cur]] = $0
	next
}
{
	if ($0 ~ /^## \[/) { cur = sec($0); seen[cur]++; next }
	if ($0 == "") next
	j = pos[cur]
	while (j < gn[cur] && gold[cur, j + 1] != $0) j++
	if (j >= gn[cur]) {
		if (bad[cur]++ < 5) print "BAD " cur ": " $0
		next
	}
	pos[cur] = j + 1
	ok[cur]++
}
END {
	errs = 0
	for (i = 1; i <= ns; i++) {
		p = order[i]
		if (!(p in seen)) { print "MISSING section " p; errs++; continue }
		if (bad[p]) { print "BAD lines " p " " bad[p]; errs++ }
		if (ok[p] < 1) { print "EMPTY section " p; errs++ }
		else print "SECTION " p " ok " ok[p]
	}
	print errs ? "B112-NETSTAT-GATE FAIL" : "B112-NETSTAT-GATE PASS"
	exit errs ? 1 : 0
}' "$G" "$T/out"
