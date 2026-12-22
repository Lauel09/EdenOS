#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# B95 netstat probe: -rs routing statistics diffed exactly against the host
# golden (numbers, sign and plural endings normalized), -g multicast membership
# format validated row by row (the live membership set is machine-specific;
# exact -g parity with the host binary is checked by B95-netstat-build.sh).
# The sign is normalized because the 32-bit rtstat counters are signed shorts
# (Kernel/xnu/bsd/net/route.h) that wrap negative, while the host golden comes
# from the 64-bit NET_RT_STAT_64 path.
set -u
N=${NETSTAT:-/usr/sbin/netstat}
mode=${1:-check}

normrs() {
	awk '{
		line = $0
		gsub(/-?[0-9]+/, "N", line)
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

runrs() {
	echo "## netstat $*"
	out=$("$N" "$@" 2>&1)
	rc=$?
	printf '%s\n' "$out" | normrs
	echo "## rc=$rc"
}

checkg() {
	stats=0
	case " $* " in *" -s "*) stats=1 ;; esac
	echo "## netstat $*"
	"$N" "$@" > "$T/g.out" 2>&1
	rc=$?
	awk -v known="$IFNAMES" -v stats="$stats" '
	function bad() { errs++; print "BAD " $0 }
	function mc() {
		if ($0 ~ /^\t(inet|inet6|link) [^ ].*$/) {
			ad = substr($0, 2); sub(/^[a-z0-9]+ /, "", ad)
			fam = substr($0, 2, index(substr($0, 2), " ") - 1)
			if (fam == "inet" && ad !~ /^[0-9]+\.[0-9]+\.[0-9]+\.[0-9]+$/) bad()
			else if (fam == "inet6" && ad !~ /^[0-9a-fA-F:]+(%[A-Za-z0-9]+)?$/) bad()
			else if (fam == "link" && ad !~ /^[0-9a-f]+(:[0-9a-f]+)*$/) bad()
			else mca++
		} else if ($0 ~ /^\t(igmpv[123]|igmpv\?\([0-9]+\)|mldv[12]|mldv\?\([0-9]+\)) flags=[0-9a-f]+<[A-Z,]*>( rv [0-9]+ qi [0-9]+ qri [0-9]+ uri [0-9]+)?$/) {
			mci++
		} else if ($0 ~ /^\t\tgroup ([0-9a-fA-F:.]+|[0-9]+\.[0-9]+\.[0-9]+\.[0-9]+)(%[A-Za-z0-9]+)? mode (include|exclude|\([0-9]+\))$/) {
			mcg++
		} else if ($0 ~ /^\t\t\tmcast-macaddr [0-9a-f]+(:[0-9a-f]+){5}$/) {
			mcm++
		} else {
			bad()
		}
	}
	BEGIN { sect = 0; for (i = 1; i <= split(known, a, " "); i++) ok[a[i]] = 1 }
	$0 == "Link-layer Multicast Group Memberships" { sect = 1; print "SECTION link"; next }
	$0 == "IPv4 Multicast Group Memberships" { sect = 2; print "SECTION inet"; next }
	$0 == "IPv6 Multicast Group Memberships" { sect = 3; print "SECTION inet6"; next }
	$0 == "" { next }
	stats+0 && sect == 3 && $0 ~ /^[A-Za-z0-9._-]+:$/ {
		ifn = substr($0, 1, length($0) - 1)
		if (!(ifn in ok)) bad()
		else mcif++
		next
	}
	mcif && /^\t/ { mc(); next }
	index($0, "Group") == 1 && index($0, "Netif") > 0 {
		if (sect == 0 || hdr[sect]++)
			bad()
		else
			print "HEADER ok"
		next
	}
	{
		n = split($0, f, "\t")
		if (sect == 0 || n < 2 || n > 3) { bad(); next }
		g = f[1]; sub(/ +$/, "", g)
		ll = f[2]; sub(/ +$/, "", ll)
		ifn = (n >= 3) ? f[3] : ""
		if (sect == 1) {
			if (g !~ /^[0-9a-f]+(:[0-9a-f]+){5}$/) bad()
		} else if (sect == 2) {
			if (g !~ /^[0-9]+\.[0-9]+\.[0-9]+\.[0-9]+$/) bad()
		} else {
			split(g, z, "%")
			if (z[1] !~ /^[0-9a-fA-F]*:[0-9a-fA-F:]*$/) bad()
			if (length(z) == 2 && z[2] != ifn) bad()
		}
		if (ll != "<none>" && ll != "<invalid>" &&
		    ll !~ /^[0-9a-f]+(:[0-9a-f]+){5}$/) bad()
		if (ifn != "" && !(ifn in ok)) bad()
		rows++
	}
	END {
		if (hdr[1] != 1 || hdr[2] != 1 || hdr[3] != 1) errs++
		if (stats+0 && (mcif == 0 || mca == 0 || mci == 0 || mcg == 0)) errs++
		print "ROWS " (errs ? "bad " errs : "ok")
		if (stats+0) print "MCSTAT " (errs ? "bad " errs : "ok")
	}' "$T/g.out"
	echo "## rc=$rc"
}

IFNAMES=$(ifconfig -l 2>/dev/null)

emit() {
	runrs -rs
	checkg -g
	checkg -gn
	checkg -g -s
}

T=$(mktemp -d "${TMPDIR:-/tmp}/b95.XXXXXX")
trap 'rm -rf "$T"' EXIT

if [ "$mode" = gen ]; then
	emit
	exit 0
fi

G=${B95_NETSTAT_GOLDEN:-}
if [ -z "$G" ]; then
	for c in /usr/local/share/B95/B95-netstat-golden.txt \
	    "$(dirname "$0")/B95-netstat-golden.txt"; do
		if [ -f "$c" ]; then G=$c; break; fi
	done
fi
[ -n "$G" ] || { echo "B95-NETSTAT-GATE FAIL no golden" >&2; exit 1; }

emit > "$T/out"
if diff -u "$G" "$T/out" > "$T/diff" 2>&1; then
	echo "B95-NETSTAT-GATE PASS"
else
	echo "B95-NETSTAT-GATE FAIL (see diff)"
	head -40 "$T/diff"
	exit 1
fi
