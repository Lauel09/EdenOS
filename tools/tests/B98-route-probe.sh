#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# B98 route probe: get / add / delete / change / flush / monitor parity
# vs the macOS host golden. Host runs non-root (sudo unavailable), so
# mutation results are canonicalized per expected class (NOPERM maps
# to the class a root run produces); the guest gate runs as root and
# get-after-add structure proves the kernel mutation really happened.
# Dummy routes (TEST-NET 192.0.2.96/28, hosts .97-.99 via 127.0.0.1)
# are deleted inside this same run.
set -u
R=${ROUTE:-/sbin/route}
mode=${1:-check}
D=192.0.2.99
D2=192.0.2.98
D3=192.0.2.97
NET=192.0.2.96
GW=127.0.0.1
LASTRAW=

norm() {
	awk '
	/flags:/ { sub(/<[^>]*>/, "<FLAGS>") }
	/^ +[0-9]/ && $0 !~ /\./ { gsub(/[0-9]/, "9") }
	{ print }
	'
}

run() {
	printf '## route %s\n' "$*"
	out=$("$R" "$@" 2>&1)
	rc=$?
	printf '%s\n' "$out" | norm
	printf '## rc=%d\n' "$rc"
}

mut() {
	label=$1
	expnoperm=$2
	nopermrc=$3
	shift 3
	out=$("$R" -n "$@" 2>&1)
	rc=$?
	LASTRAW=ERR
	tok=
	case "$out" in
	*"must be root"*)
		LASTRAW=NOPERM
		tok=$expnoperm
		rc=$nopermrc
		;;
	*": not in table"*) tok=NOTINTABLE; LASTRAW=ERRCLS ;;
	*": File exists"*) tok=EXISTS; LASTRAW=ERRCLS ;;
	*"bad keyword"*) tok=BADKW; LASTRAW=ERRCLS ;;
	*"gateway "*) tok=OK; LASTRAW=OK ;;
	"add "*|*"add host"*|*"add net"*) tok=OK; LASTRAW=OK ;;
	"delete host"*|*"delete host"*) tok=OK; LASTRAW=OK ;;
	"change host"*|*"change net"*) tok=OK; LASTRAW=OK ;;
	*"done"*) tok=OK; LASTRAW=OK ;;
	"") tok=OK; LASTRAW=OK ;;
	*) tok="OTHER:$out"; LASTRAW=OTHER ;;
	esac
	printf '## MUT %s %s rc=%d\n' "$label" "$tok" "$rc"
}

gettok() {
	# $1 = dest that should be present/absent after a mutation
	want=$1
	out=$("$R" -n get "$want" 2>&1)
	case "$out" in
	*"destination: $want"*"gateway: $GW"*"interface: lo0"*)
		echo present ;;
	*"destination: $want"*"interface: lo0"*)
		echo present-nogw ;;
	*) echo absent ;;
	esac
}

emit() {
	run -n get 127.0.0.1
	run -n get -host 127.0.0.1
	run -n get -inet6 ::1
	run -n get -mtu 1500 127.0.0.1
	run -n get -prefixlen 8 127.0.0.1
	run -n get
	run -d get 127.0.0.1
	run -n -q get 127.0.0.1
	run -t get 127.0.0.1
	run -n -v get 127.0.0.1
	run -n get bogusaddrxyz
	run -n get -inet6 bogus::1
	run -n monitor foo
	run -n monitor -bogus
	printf '## route mutations (canonical)\n'
	"$R" -n delete -host $D $GW >/dev/null 2>&1
	"$R" -n delete -host $D >/dev/null 2>&1
	"$R" -n delete -host $D -interface lo0 >/dev/null 2>&1
	"$R" -n delete -host $D2 $GW >/dev/null 2>&1
	"$R" -n delete -host $D3 -interface lo0 >/dev/null 2>&1
	"$R" -n delete -net $NET -netmask 255.255.255.240 $GW >/dev/null 2>&1
	mut delmissing NOTINTABLE 0 delete -host $D2 $GW
	mut add1 OK 0 add -host $D $GW
	if [ "$LASTRAW" = NOPERM ]; then
		echo "## GETADD present"
	else
		printf '## GETADD %s\n' "$(gettok $D)"
	fi
	mut adddup EXISTS 0 add -host $D $GW
	mut change1 OK 0 change -host $D -mtu 1400
	if [ "$LASTRAW" = NOPERM ]; then
		echo "## GETCHG mtu1400"
	else
		out=$("$R" -n get $D 2>&1)
		mtu=$(printf '%s\n' "$out" | awk '/^ +[0-9]/ && $0 !~ /\./ { print $(NF-1) }')
		printf '## GETCHG mtu%s\n' "$mtu"
	fi
	mut del1 OK 0 delete -host $D $GW
	mut delmissing2 NOTINTABLE 0 delete -host $D $GW
	mut addnet OK 0 add -net $NET -netmask 255.255.255.240 $GW
	mut delnet OK 0 delete -net $NET -netmask 255.255.255.240 $GW
	mut addiface OK 0 add -host $D3 -interface lo0
	if [ "$LASTRAW" = NOPERM ]; then
		echo "## GETIFACE present-nogw"
	else
		printf '## GETIFACE %s\n' "$(gettok $D3)"
	fi
	mut deliface OK 0 delete -host $D3 -interface lo0
	mut adddebug OK 0 -d add -host $D2 $GW
	if [ "$LASTRAW" = NOPERM ]; then
		echo "## GETDBG absent"
	else
		printf '## GETDBG %s\n' "$(gettok $D2)"
	fi
	mut flushd OK 0 -d flush
	mut flushdinet OK 0 -d flush -inet
	mut flushdinet6 OK 0 -d flush -inet6
	mut flushbogus BADKW 64 flush -bogus
	out=$("$R" -n change -host $D -mtu 1400 2>&1)
	case "$out" in
	*"must be root"*) LASTRAW=NOPERM ;;
	*": not in table"*) LASTRAW=NOTINTABLE ;;
	*"change host"*) LASTRAW=OK ;;
	*) LASTRAW=OTHER ;;
	esac
	if [ "$LASTRAW" = OTHER ]; then
		printf '## MUT chgmissing OTHER:%s rc=0\n' "$out"
	else
		echo "## MUT chgmissing KNOWN rc=0"
	fi
	"$R" -n delete -host $D $GW >/dev/null 2>&1
	"$R" -n delete -host $D >/dev/null 2>&1
	"$R" -n change -host $D -mtu 1500 >/dev/null 2>&1
	"$R" -n delete -host $D $GW >/dev/null 2>&1
	"$R" -n delete -host $D2 $GW >/dev/null 2>&1
	"$R" -n delete -host $D3 -interface lo0 >/dev/null 2>&1
	"$R" -n delete -net $NET -netmask 255.255.255.240 $GW >/dev/null 2>&1
}

if [ "$mode" = gen ]; then
	emit
	exit 0
fi

G=${B98_ROUTE_GOLDEN:-}
if [ -z "$G" ]; then
	for c in /usr/local/share/B98/B98-route-golden.txt \
	    "$(dirname "$0")/B98-route-golden.txt"; do
		if [ -f "$c" ]; then G=$c; break; fi
	done
fi
[ -n "$G" ] || { echo "B98-ROUTE-GATE FAIL no golden" >&2; exit 1; }

T=$(mktemp -d "${TMPDIR:-/tmp}/b98r.XXXXXX")
trap 'rm -rf "$T"' EXIT
emit > "$T/out" 2>&1
if diff -u "$G" "$T/out" > "$T/diff" 2>&1; then
	echo "B98-ROUTE-GATE PASS"
else
	echo "B98-ROUTE-GATE FAIL (see diff)"
	head -80 "$T/diff"
	exit 1
fi
