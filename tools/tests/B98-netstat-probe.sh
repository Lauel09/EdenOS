#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# B98 netstat probe: -i -s / -I <if> -s per-interface protocol sections
# (tcp/udp/ip6/icmp6) grouped by protocol, as Apple's netstat prints them.
# Counter values and plural endings are normalized (guest counters differ
# from the host's); section order, headers and detail texts are pinned.
# The interface table itself is validated structurally (row counts and
# addresses are machine state, already pinned by B81).  Exact parity of
# the built binary against /usr/sbin/netstat on the host is checked by
# B98-netstat-build.sh.
set -u
N=${NETSTAT:-/usr/sbin/netstat}
mode=${1:-check}

normdetail() {
	awk '{
		line = $0
		sub(/^\t[0-9]+/, "\tN", line)
		out = ""; rest = line
		while (match(rest, /[A-Za-z]+/)) {
			w = substr(rest, RSTART, RLENGTH)
			if (w ~ /ies$/) w = substr(w, 1, length(w) - 3) "y"
			if (w ~ /s$/) w = substr(w, 1, length(w) - 1)
			if (w ~ /e$/) w = substr(w, 1, length(w) - 1)
			out = out substr(rest, 1, RSTART - 1) w
			rest = substr(rest, RSTART + RLENGTH)
		}
		print out rest
	}'
}

# case 1: -I lo0 -s -- header, structural table check, pinned sections
case_lo0() {
	echo "## netstat -I lo0 -s"
	"$N" -I lo0 -s > "$T/o" 2>&1
	rc=$?
	awk '
	NR == 1 { ok = ($0 ~ /^Name +Mtu +Network +Address +Ipkts Ierrs +Opkts Oerrs +Coll$/); print "HDR " (ok ? "ok" : "bad"); next }
	/^(tcp|udp|ip6|icmp6) on / { sect++; next }
	sect == 0 { if ($0 !~ /^lo0\*? /) bad++; rows++; next }
	{ d++ }
	END { print "ROWS " (bad || rows == 0 ? "bad" : "ok"); print "DETAIL " (d ? "ok" : "bad") }
	' "$T/o"
	awk '/^(tcp|udp|ip6|icmp6) on / { print }' "$T/o"
	awk '/^tcp on /,0' "$T/o" | normdetail
	echo "## rc=$rc"
	# -ss: only nonzero detail lines
	echo "## netstat -I lo0 -ss"
	"$N" -I lo0 -ss > "$T/o" 2>&1
	rc=$?
	awk '
	NR == 1 { next }
	/^(tcp|udp|ip6|icmp6) on / { sect = 1; print; next }
	sect == 0 { next }
	/^\t[0-9]/ { v = substr($0, 2) + 0; if (v == 0) bad++; next }
	{ bad++ }
	END { print "SS " (bad ? "bad" : "ok") }
	' "$T/o"
	echo "## rc=$rc"
	# -f filters
	echo "## netstat -I lo0 -s -f inet"
	"$N" -I lo0 -s -f inet > "$T/o" 2>&1; rc=$?
	awk '/^(tcp|udp|ip6|icmp6) on /' "$T/o"
	echo "## rc=$rc"
	echo "## netstat -I lo0 -s -f inet6"
	"$N" -I lo0 -s -f inet6 > "$T/o" 2>&1; rc=$?
	awk '/^(tcp|udp|ip6|icmp6) on /' "$T/o"
	echo "## rc=$rc"
	# bogus interface: header only
	echo "## netstat -I bogus0 -s"
	out=$("$N" -I bogus0 -s 2>&1); rc=$?
	printf '%s\n' "$out"
	echo "## rc=$rc"
}

# case 2: -i -s -- sections grouped by protocol over all interfaces
case_all() {
	echo "## netstat -i -s grouped"
	"$N" -i -s > "$T/o" 2>&1
	rc=$?
	awk -v known="$IFNAMES" '
	function chk(proto,   n,i) {
		n = split(prev[proto], a, " ")
		k = split(known, b, " ")
		if (n != k) return 0
		for (i = 1; i <= n; i++) if (a[i] != b[i]) return 0
		return 1
	}
	/^(tcp|udp|ip6|icmp6) on / {
		line = $0
		sub(/:$/, "", line)
		split(line, f, " on ")
		p = f[1]; ifn = f[2]
		if (p != cur) {
			if (cur != "" && seen[cur]) bad++
			if (seen[p]) bad++
			ord = ord " " p; seen[p] = 1; cur = p
		}
		prev[p] = prev[p] (prev[p] ? " " : "") ifn
		next
	}
	/^link heuristics on / { lh++; lhafter = (p == "icmp6" || p == ""); next }
	END {
		okall = chk("tcp") && chk("udp") && chk("ip6") && chk("icmp6")
		print "GROUP " (bad || !okall || ord != " tcp udp ip6 icmp6" ? "bad" : "ok")
		print "ORDER" ord
		print "LINKHEUR " ((lh == 0 || lhafter) ? "ok" : "bad")
	}
	' "$T/o"
	echo "## rc=$rc"
}

emit() {
	case_lo0
	case_all
}

T=$(mktemp -d "${TMPDIR:-/tmp}/b98.XXXXXX")
trap 'rm -rf "$T"' EXIT
IFNAMES=$(ifconfig -l 2>/dev/null)

if [ "$mode" = gen ]; then
	emit
	exit 0
fi

G=${B98_NETSTAT_GOLDEN:-}
if [ -z "$G" ]; then
	for c in /usr/local/share/B98/B98-netstat-golden.txt \
	    "$(dirname "$0")/B98-netstat-golden.txt"; do
		if [ -f "$c" ]; then G=$c; break; fi
	done
fi
[ -n "$G" ] || { echo "B98-NETSTAT-GATE FAIL no golden" >&2; exit 1; }

emit > "$T/out"
if diff -u "$G" "$T/out" > "$T/diff" 2>&1; then
	echo "B98-NETSTAT-GATE PASS"
else
	echo "B98-NETSTAT-GATE FAIL (see diff)"
	head -60 "$T/diff"
	exit 1
fi
