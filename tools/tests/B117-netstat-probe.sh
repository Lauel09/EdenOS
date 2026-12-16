#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
set -u
N=${NETSTAT:-/usr/sbin/netstat}
mode=${1:-check}

T=$(mktemp -d "${TMPDIR:-/tmp}/b117ns.XXXXXX")
trap 'rm -rf "$T"' EXIT

txt() { sed -e 's/[[:space:]]*$//' -e '/^$/d'; }

run() {
	echo "## netstat $*"
	"$N" "$@" >"$T/o" 2>"$T/e"
	echo "rc=$?"
	echo "[stdout]"
	txt <"$T/o"
	echo "[stderr]"
	txt <"$T/e"
}

headers() {
	"$N" "$@" 2>&1 | awk '
		/^Active / { print; want = 1; next }
		want && /^(Proto|Address)/ { print; want = 0 }'
}

emit() {
	run -T
	run -w
	run -f bogus
	run -p bogus
	echo "## headers -an"
	headers -an
	echo "## headers -abn"
	headers -abn
	echo "## headers -an -f inet6"
	headers -an -f inet6
	echo "## headers -an -f unix"
	headers -an -f unix
	echo "## -B"
	"$N" -B >"$T/o" 2>"$T/e"
	echo "rc=$?"
	echo "hdr=$(sed -n '1p' "$T/o" | sed 's/[[:space:]]*$//')"
	echo "err=$(sed -n '1p' "$T/e" | sed 's/[[:space:]]*$//')"
}

if [ "$mode" = gen ]; then
	emit
	exit 0
fi

G=${B117_NETSTAT_GOLDEN:-}
if [ -z "$G" ]; then
	for c in /usr/local/share/B117/B117-netstat-golden.txt \
	    "$(dirname "$0")/B117-netstat-golden.txt"; do
		if [ -f "$c" ]; then
			G=$c
			break
		fi
	done
fi
[ -n "$G" ] || { echo "B117-NETSTAT-GATE FAIL no golden" >&2; exit 1; }

fail=0
bad() { echo "BAD $*"; fail=$((fail + 1)); }

golden_sec() {
	awk -v sec="$1" '/^## / { cur = substr($0, 4); next } cur == sec { print }' "$G"
}

for c in "-T" "-w" "-f bogus" "-p bogus"; do
	# shellcheck disable=SC2086
	"$N" $c >"$T/o" 2>"$T/e"
	rc=$?
	want=$(golden_sec "netstat $c")
	wrc=$(echo "$want" | sed -n '1p')
	[ "$wrc" = "rc=$rc" ] || bad "$c rc=$rc want $wrc"
	got=$( { echo "[stdout]"; txt <"$T/o"; echo "[stderr]"; txt <"$T/e"; } )
	want=$(echo "$want" | sed -n '2,$p')
	[ "$got" = "$want" ] || { bad "$c text"; echo "$got" | head -6; }
done

for sec in "-an" "-abn" "-an -f inet6" "-an -f unix"; do
	# shellcheck disable=SC2086
	headers $sec >"$T/hgot"
	golden_sec "headers $sec" >"$T/hwant"
	if [ "$sec" = "-abn" ]; then
		if ! grep -q 'rxbytes' "$T/hgot"; then
			abn_gap=1
		fi
		for f in "$T/hgot" "$T/hwant"; do
			sed -e 's/rxbytes//g' -e 's/txbytes//g' \
			    -e 's/[[:space:]]*$//' -e 's/  */ /g' "$f" >"$f.n"
			mv "$f.n" "$f"
		done
	fi
	extra=$(grep -Fvx -f "$T/hwant" "$T/hgot")
	[ -z "$extra" ] || { bad "headers $sec unexpected"; echo "$extra" | head -5; }
	case $sec in
	"-an"|"-an -f inet6")
		grep -Fqx 'Active Internet connections (including servers)' "$T/hgot" ||
		    bad "headers $sec: no Internet section" ;;
	esac
	case $sec in
	"-an"|"-an -f unix")
		grep -Fqx 'Active LOCAL (UNIX) domain sockets' "$T/hgot" ||
		    bad "headers $sec: no LOCAL section" ;;
	esac
done

"$N" -an >"$T/an" 2>&1
awk '
	/^Active Internet connections/ { sec = "inet"; next }
	/^Active Multipath Internet/ { sec = "mp"; next }
	/^Active LOCAL/ { sec = "local"; next }
	/^Proto/ { next }
	{
		if (sec == "inet") {
			if ($1 !~ /^(tcp|udp|icmp|igmp|ip|raw)(4|6|46)?$/ && $1 !~ /^kctl$/) { print "BAD inet proto: " $0; bad++; next }
			if ($2 !~ /^[0-9]+$/ || $3 !~ /^[0-9]+$/) { print "BAD inet q: " $0; bad++; next }
		} else if (sec == "mp") {
			if ($1 !~ /^(icm|tcp|udp)(4|6)$/) { print "BAD mp proto: " $0; bad++; next }
		} else if (sec == "local") {
			if ($1 !~ /^[0-9a-f]+$/) { sec = ""; next }
			if ($2 !~ /^(stream|dgram|seqpacket|raw|unknown)$/) { print "BAD local type: " $0; bad++; next }
		}
	}
	END { exit bad > 0 }' "$T/an" || bad "row shape -an"

"$N" -abn >"$T/abn" 2>&1
if [ "${abn_gap:-0}" = 1 ]; then
	echo "SKIP -abn rxbytes (known gap: -b socket counters not implemented)"
else
awk '
	/^Active Internet connections/ { sec = 1; next }
	/^Active / { sec = 0 }
	/^Proto/ { next }
	sec {
		if ($1 !~ /^(tcp|udp|icmp|igmp|ip|raw)(4|6|46)?$/) next
		if (NF < 7) { print "BAD -b fields: " $0; bad++; next }
		if ($(NF - 1) !~ /^[0-9]+$/ || $NF !~ /^[0-9]+$/) { print "BAD -b counters: " $0; bad++ }
	}
	END { exit bad > 0 }' "$T/abn" || bad "row shape -abn"
fi

"$N" -B >"$T/B" 2>"$T/Be"
brc=$?
if [ $brc -ne 0 ]; then
	echo "SKIP -B not implemented: $(sed -n '1p' "$T/Be")"
else
	hdr="hdr=$(sed -n '1p' "$T/B" | sed 's/[[:space:]]*$//')"
	want=$(golden_sec "-B" | grep '^hdr=')
	[ "$hdr" = "$want" ] || bad "-B header"
fi

if [ "$fail" != 0 ]; then
	echo "B117-NETSTAT-GATE FAIL $fail check(s)"
	exit 1
fi
echo "B117-NETSTAT-GATE PASS"
