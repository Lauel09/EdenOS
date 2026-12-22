#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# B89 probe: netstat -s per-protocol output and deterministic error/usage
# paths vs the macOS host golden. Counters normalize to N; ICMP histograms
# and TCP counters newer than this kernel's struct tcpstat are dropped
# (see Docs/compat/B89.md).
set -u
N=${NETSTAT:-/usr/sbin/netstat}
mode=${1:-check}

norm() {
	awk '
	{
		line = $0
		sub(/^[^ \t]*netstat: /, "netstat: ", line)
		if (line ~ /^[A-Za-z0-9_]+:$/)
			sec = line
		if (sec == "icmp:" && (line ~ /^\t\t/ || line ~ /^\t(Output|Input) histogram:$/))
			next
		if (line ~ /RACK recovery episode|segment retransmitted in RACK recovery episodes|AccECN SYN packet with|CE received in ACE field|FIN_WAIT timeout drop/)
			next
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
	}
	'
}

run() {
	echo "## netstat $*"
	out=$("$N" "$@" 2>&1)
	rc=$?
	printf '%s\n' "$out" | norm
	echo "## rc=$rc"
}

emit() {
	run -s -p tcp
	run -s -p udp
	run -s -p ip
	run -s -p icmp
	run -s -p igmp
	run -s -p bogus
	run -s -f bogus
	run -Z
	run -f bogus
	run -l -p bogus
	run -A -p bogus
	run -i -I nosuch0
}

if [ "$mode" = gen ]; then
	emit
	exit 0
fi

G=${B89_GOLDEN:-}
if [ -z "$G" ]; then
	for c in /usr/local/share/B89/B89-netstat-golden.txt "$(dirname "$0")/B89-netstat-golden.txt"; do
		if [ -f "$c" ]; then G=$c; break; fi
	done
fi
[ -n "$G" ] || { echo "B89-NETSTAT-GATE FAIL no golden" >&2; exit 1; }

T=$(mktemp /tmp/b89.XXXXXX)
trap 'rm -f "$T"' EXIT
emit > "$T"
if diff -u "$G" "$T" > /tmp/b89.diff 2>&1; then
	echo "B89-NETSTAT-GATE PASS"
else
	echo "B89-NETSTAT-GATE FAIL (see diff)"
	head -40 /tmp/b89.diff
	exit 1
fi
