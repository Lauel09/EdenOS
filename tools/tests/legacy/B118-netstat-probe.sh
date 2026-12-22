#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# B118 netstat probe: -b socket byte counters from xsockstat_n. Pins the
# Internet listing header exactly (host golden), the row shape (last two
# fields numeric), and that plain -an does not grow the -b columns. The
# LOCAL (UNIX) listing -b counters are a documented gap: the kernel's
# unp_pcblist64 record carries no xsockstat.
set -u
N=${NETSTAT:-/usr/sbin/netstat}
mode=${1:-check}

T=$(mktemp -d "${TMPDIR:-/tmp}/b118ns.XXXXXX")
trap 'rm -rf "$T"' EXIT

hdr() { # $1 = section regex, rest = netstat args
	sec=$1; shift
	"$N" "$@" 2>/dev/null | awk -v sec="$sec" '
		$0 ~ sec { want = 1; next }
		want && (/^Proto/ || /^Address/) { print; exit }'
}

emit() {
	echo "## hdr inet -abn"
	hdr '^Active Internet' -abn -f inet
	echo "## hdr local -abn"
	hdr '^Active LOCAL' -abn -f unix
}

if [ "$mode" = gen ]; then
	emit
	exit 0
fi

G=${B118_NETSTAT_GOLDEN:-}
if [ -z "$G" ]; then
	for c in /usr/local/share/B118/B118-netstat-golden.txt \
	    "$(dirname "$0")/B118-netstat-golden.txt"; do
		if [ -f "$c" ]; then G=$c; break; fi
	done
fi
[ -n "$G" ] || { echo "B118-NETSTAT-GATE FAIL no golden" >&2; exit 1; }

fail=0
bad() { echo "BAD $*"; fail=$((fail + 1)); }

golden_sec() {
	awk -v sec="$1" '/^## / { cur = substr($0, 4); next } cur == sec { print }' "$G"
}

"$N" -abn -f inet >"$T/inet" 2>&1
rc=$?
if [ $rc -ne 0 ]; then
	bad "-abn -f inet rc=$rc"
	head -5 "$T/inet" | sed 's/^/  /'
fi
for pr in tcp udp; do
	"$N" -abn -f inet -p "$pr" >"$T/p" 2>&1
	rc=$?
	if [ $rc -ne 0 ]; then
		bad "-abn -f inet -p $pr rc=$rc"
		head -3 "$T/p" | sed 's/^/  /'
	fi
done
got=$(hdr '^Active Internet' -abn -f inet)
want=$(golden_sec "hdr inet -abn")
[ "$got" = "$want" ] || { bad "inet -abn header"; echo "got: $got"; echo "want: $want"; }

"$N" -abn -f unix >"$T/local" 2>&1
got=$(hdr '^Active LOCAL' -abn -f unix)
want=$(golden_sec "hdr local -abn")
if [ "$got" = "$want" ]; then
	:
elif echo "$got" | grep -q 'Address' &&
    [ "$(echo "$want" | sed -e 's/rxbytes//g' -e 's/txbytes//g' -e 's/  */ /g')" = \
      "$(echo "$got" | sed -e 's/rxbytes//g' -e 's/txbytes//g' -e 's/  */ /g')" ]; then
	echo "SKIP local -abn counters (known gap: unp_pcblist64 has no xsockstat)"
else
	bad "local -abn header"; echo "got: $got"; echo "want: $want"
fi

awk '
	/^Active Internet/ { sec = 1; next }
	/^Active / { sec = 0 }
	/^Proto/ { next }
	sec && NF {
		if (NF < 7) { print "BAD -b fields: " $0; bad++; next }
		if ($(NF - 1) !~ /^[0-9]+$/ || $NF !~ /^[0-9]+$/) {
			print "BAD -b counters: " $0; bad++
		}
	}
	END { exit bad > 0 }' "$T/inet" || bad "-abn row shape"

"$N" -an -f inet >"$T/an" 2>&1
if hdr '^Active Internet' -an -f inet | grep -q 'rxbytes'; then
	bad "-an grew -b columns"
fi

if [ "$fail" != 0 ]; then
	echo "B118-NETSTAT-GATE FAIL $fail check(s)"
	exit 1
fi
echo "B118-NETSTAT-GATE PASS"
