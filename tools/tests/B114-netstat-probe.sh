#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -u
N=${NETSTAT:-/usr/sbin/netstat}
if [ -n "${IFCONFIG:-}" ]; then
	IFC=$IFCONFIG
elif [ -x /usr/sbin/ifconfig ]; then
	IFC=/usr/sbin/ifconfig
else
	IFC=/sbin/ifconfig
fi
mode=${1:-check}

T=$(mktemp -d "${TMPDIR:-/tmp}/b114.XXXXXX")
trap 'rm -rf "$T"' EXIT

normcols() {
	awk '{ n = length($0); s = ""
		for (i = 1; i <= NF; i++) {
			t = $i; gsub(/[0-9]+/, "N", t)
			s = s (i > 1 ? " " : "") t
		}
		print n (s == "" ? "" : " " s) }'
}
normdig() { sed -E 's/[0-9]+/N/g'; }

emit() {
	echo "## [-i -R]"
	"$N" -i -R >"$T/o" 2>&1
	echo "## rc=$?"
	sed -n '1p' "$T/o"
	sed -n '2,$p' "$T/o" | normcols
	echo "## [-i -Rx]"
	"$N" -i -Rx >"$T/o" 2>&1
	echo "## rc=$?"
	sed -n '1p' "$T/o"
	sed -n '2,$p' "$T/o" | normcols
	echo "## [-i -R -I lo0]"
	"$N" -i -R -I lo0 >"$T/o" 2>&1
	echo "## rc=$?"
	normcols <"$T/o"
	echo "## [-i -R -I bogus]"
	"$N" -i -R -I bogus >"$T/o" 2>&1
	echo "## rc=$?"
	normdig <"$T/o"
	echo "## [-S -I lo0]"
	"$N" -S -I lo0 >"$T/o" 2>&1
	echo "## rc=$?"
	normdig <"$T/o"
	echo "## [-S -I bogus]"
	"$N" -S -I bogus >"$T/o" 2>&1
	echo "## rc=$?"
	normdig <"$T/o"
}

if [ "$mode" = gen ]; then
	emit
	exit 0
fi

G=${B114_NETSTAT_GOLDEN:-}
if [ -z "$G" ]; then
	for c in /usr/local/share/B114/B114-netstat-golden.txt \
	    "$(dirname "$0")/B114-netstat-golden.txt"; do
		if [ -f "$c" ]; then
			G=$c
			break
		fi
	done
fi
[ -n "$G" ] || { echo "B114-NETSTAT-GATE FAIL no golden" >&2; exit 1; }

if [ "$mode" = exact ]; then
	emit >"$T/out" 2>&1
	if diff -u "$G" "$T/out" >"$T/diff" 2>&1; then
		echo "B114-NETSTAT-GATE PASS"
	else
		echo "B114-NETSTAT-GATE FAIL (see diff)"
		head -60 "$T/diff"
		exit 1
	fi
	exit 0
fi

fail=0
bad() { echo "BAD $*"; fail=$((fail + 1)); }
golden_sec() {
	awk -v sec="$1" '
		/^## \[/ { cur = $0; sub(/^## \[/, "", cur); sub(/\]$/, "", cur); next }
		cur == sec && !done && $0 !~ /^## rc=/ { print; done = 1 }' "$G"
}

"$N" -i -R >"$T/r" 2>&1 || bad "-R rc=$?"
[ "$(sed -n '1p' "$T/r")" = "$(golden_sec "-i -R")" ] || bad "-R header: $(sed -n '1p' "$T/r")"
"$N" -i -Rx >"$T/rx" 2>&1 || bad "-Rx rc=$?"
[ "$(sed -n '1p' "$T/rx")" = "$(golden_sec "-i -Rx")" ] || bad "-Rx header: $(sed -n '1p' "$T/rx")"

"$IFC" -l >"$T/ifs" 2>/dev/null || bad "ifconfig -l"
for pair in "0:$T/r" "1:$T/rx"; do
	wantx=${pair%%:*}; f=${pair#*:}
	sed -n '2,$p' "$f" | awk -v wantx="$wantx" -v ifs="$(cat "$T/ifs")" '
	BEGIN {
		n = split(ifs, a, " ")
		for (i = 1; i <= n; i++) known[a[i]] = 1
	}
	{
		if (NF < 5) { print "BAD fields: " $0; bad++; next }
		if ($1 !~ /^0x[0-9a-f]+$/) { print "BAD proto: " $0; bad++; next }
		if ($2 !~ /^([0-9a-f]{1,2}:){5}[0-9a-f]{1,2}$/) { print "BAD lladdr: " $0; bad++; next }
		if (!($3 in known)) { print "BAD netif: " $0; bad++; next }
		if ($4 !~ /^(permanent|expired|([0-9]+d)?([0-9]+h)?([0-9]+m)?[0-9]+s)$/) { print "BAD expire: " $0; bad++; next }
		if ($5 !~ /^[0-9]+$/) { print "BAD refs: " $0; bad++; next }
		j = 6
		if (j <= NF && $j ~ /^[0-9]+$/) j++
		if (wantx) {
			if (j <= NF && $j == "none") j++
			if (j <= NF && ($j == "unknown" || $j ~ /^-?[0-9]+$/)) j++
			if (j <= NF && ($j ~ /^(off|unknown|poor|good)$/ || $j ~ /^-?[0-9]+$/)) j++
			if (j <= NF && ($j ~ /^(unknown|near|general|far)$/ || $j ~ /^-?[0-9]+$/)) j++
		}
		if (j <= NF) { print "BAD extra: " $0; bad++ }
	}
	END { exit bad > 0 }' || bad "row shape (wantx=$wantx)"
done

"$N" -i -R -I bogus >"$T/o" 2>&1; rc=$?
[ "$rc" = 1 ] || bad "-R bogus rc=$rc"
grep -qx 'interface name is not valid: bogus' "$T/o" || bad "-R bogus text: $(cat "$T/o")"

"$N" -S -I lo0 >"$T/o" 2>&1; rc=$?
[ "$rc" = 0 ] || bad "-S lo0 rc=$rc"
awk '
	NR == 1 { if ($0 != "") { print "BAD -S first line"; bad++ } next }
	NR == 2 {
		if ($0 !~ /^lo0: [0-9][0-9]:[0-9][0-9]:[0-9][0-9] $/) {
			print "BAD -S head: [" $0 "]"; bad++
		}
		next
	}
	NR == 3 { if ($0 != "interface state:") { print "BAD -S state hdr"; bad++ } next }
	{
		if ($0 !~ /^\t/) { print "BAD -S field: [" $0 "]"; bad++; next }
		line = $0
		sub(/^\t/, "", line)
		while (line != "") {
			if (match(line, /^(lqm|rrc|availability): /)) {
				line = substr(line, RLENGTH + 1)
				if (match(line, /^"[a-z]+"/)) { line = substr(line, RLENGTH + 1) }
				else if (match(line, /^invalid\(-?[0-9]+\)/)) { line = substr(line, RLENGTH + 1) }
				else if (match(line, /^"invalid\(-?[0-9]+\)"/)) { line = substr(line, RLENGTH + 1) }
				else { print "BAD -S value: " $0; bad++; break }
				sub(/^\t/, "", line)
			} else { print "BAD -S token: " $0; bad++; break }
		}
	}
	END { exit bad > 0 }' "$T/o" || bad "-S lo0 shape"

"$N" -S -I bogus >"$T/o" 2>&1; rc=$?
[ "$rc" = 0 ] || bad "-S bogus rc=$rc"
grep -qx 'Invalid interface name' "$T/o" || bad "-S bogus text: $(cat "$T/o")"

if [ "$fail" != 0 ]; then
	echo "B114-NETSTAT-GATE FAIL $fail check(s)"
	exit 1
fi
echo "B114-NETSTAT-GATE PASS"
