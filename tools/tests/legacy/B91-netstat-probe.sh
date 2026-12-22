#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# B91 netstat probe: -m/-mm/-mmm/-mmmm mbuf reports, -w interval displays and
# deterministic error paths against the macOS host golden.  Numbers normalize
# to N; the kernel-dependent mbuf tags table is excluded (the ravynOS kernel
# has no kern.ipc.mb_tag_stats; see Docs/compat/B91.md).
set -u
N=${NETSTAT:-/usr/sbin/netstat}
mode=${1:-check}

normf() {
	awk '
	BEGIN {
		n = split("data|oob data|ancillary data|packet headers|socket structures|protocol control blocks|routing table entries|IMP host table entries|address resolution tables|fragment reassembly queue headers|socket names and addresses|socket options|access rights|interface addresses|packet tags", a, "|")
		for (i = 1; i <= n; i++)
			known[a[i]] = 1
	}
	function emit(l) {
		if (l == "") {
			pend++
			return
		}
		while (pend > 0) {
			print ""
			pend--
		}
		print l
	}
	function canon(line,   out, rest, m, after) {
		out = ""
		rest = line
		while (match(rest, /[0-9]+/)) {
			out = out substr(rest, 1, RSTART - 1)
			m = substr(rest, RSTART, RLENGTH)
			after = substr(rest, RSTART + RLENGTH, 1)
			if (after ~ /[A-Za-z]/)
				out = out m
			else
				out = out "N"
			rest = substr(rest, RSTART + RLENGTH)
		}
		return out rest
	}
	{
		line = $0
		if (line == "mbuf tags:") {
			skip = 1
			pend = 0
			next
		}
		if (skip) {
			if (line ~ /^## /)
				skip = 0
			else
				next
		}
		gsub(/[0-9]+(\.[0-9]+)? (KB|MB)$/, "N", line)
		gsub(/[0-9]+(\.[0-9]+)? KB/, "N KB", line)
		gsub(/[0-9]+(\.[0-9]+)? MB/, "N MB", line)
		line = canon(line)
		if (line ~ /[0-9]/ || line != $0)
			gsub(/  +/, " ", line)
		if (line ~ /mbufs allocated to /) {
			name = line
			sub(/.*mbufs allocated to /, "", name)
			if (!(name in known) && name != "caches" &&
			    name !~ /^<mbuf type N>$/)
				emit("## BAD-ALLOC " name)
			next
		}
		if (line ~ /^N requests for memory (denied|delayed)$/ ||
		    line ~ /^N calls to drain routines$/ ||
		    line ~ /^N KB returned to the system$/)
			next
		emit(line)
	}'
}

run() {
	echo "## netstat $*"
	out=$("$N" "$@" 2>&1)
	rc=$?
	printf '%s\n' "$out" | normf
	echo "## rc=$rc"
}

normp() {
	awk '
	{
		line = $0
		gsub(/[0-9]+/, "N", line)
		out = ""
		rest = line
		while (match(rest, /[A-Za-z]+/)) {
			w = substr(rest, RSTART, RLENGTH)
			if (w ~ /ies$/)
				w = substr(w, 1, length(w) - 3) "y"
			if (w ~ /s$/)
				w = substr(w, 1, length(w) - 1)
			if (w ~ /e$/)
				w = substr(w, 1, length(w) - 1)
			out = out substr(rest, 1, RSTART - 1) w
			rest = substr(rest, RSTART + RLENGTH)
		}
		print out rest
	}'
}

runwp() {
	echo "## netstat $*"
	t=$(mktemp "${TMPDIR:-/tmp}/b91p.XXXXXX")
	"$N" "$@" > "$t" 2>&1 &
	p=$!
	sleep 4
	kill "$p" 2>/dev/null
	wait "$p" 2>/dev/null || true
	awk 'NR > 1 && /^[a-z0-9]+:$/ { exit } { print }' "$t" | normp
	if [ "$(grep -c '^[a-z0-9]*:$' "$t")" -ge 2 ]; then
		echo "## repeated"
	fi
	echo "## rc=killed"
	rm -f "$t"
}

runw() {
	echo "## netstat $*"
	t=$(mktemp "${TMPDIR:-/tmp}/b91w.XXXXXX")
	"$N" "$@" > "$t" 2>&1 &
	p=$!
	sleep 4
	kill "$p" 2>/dev/null
	wait "$p" 2>/dev/null || true
	head -4 "$t" | normf
	echo "## rc=killed"
	rm -f "$t"
}

emit() {
	run -m
	run -mm
	run -mmm
	run -mmmm
	runw -w 1
	runw -I lo0 -w 1
	runw -d -w 1
	runwp -w 1 -s -p udp
	run -w 1 -s -p bogus
}

if [ "$mode" = gen ]; then
	emit
	exit 0
fi

G=${B91_NETSTAT_GOLDEN:-}
if [ -z "$G" ]; then
	for c in /usr/local/share/B91/B91-netstat-golden.txt "$(dirname "$0")/B91-netstat-golden.txt"; do
		if [ -f "$c" ]; then G=$c; break; fi
	done
fi
[ -n "$G" ] || { echo "B91-NETSTAT-GATE FAIL no golden" >&2; exit 1; }

T=$(mktemp "${TMPDIR:-/tmp}/b91.XXXXXX")
D=$(mktemp "${TMPDIR:-/tmp}/b91d.XXXXXX")
trap 'rm -f "$T" "$D"' EXIT
emit > "$T"
if diff -u "$G" "$T" > "$D" 2>&1; then
	echo "B91-NETSTAT-GATE PASS"
else
	echo "B91-NETSTAT-GATE FAIL (see diff)"
	head -40 "$D"
	exit 1
fi
