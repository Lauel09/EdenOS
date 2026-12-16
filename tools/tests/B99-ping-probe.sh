#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# B99 probe: ping/ping6 loopback parity edges (-c/-t/-i/-W minimums, exit
# codes, resolution failures) against the macOS host golden. See
# Docs/compat/B99.md. -i minimum cases emit an IRULE token: the denial is
# uid-dependent (only the super-user may use interval < 0.002s), so the
# probe verifies the observed class matches the uid expectation instead of
# pinning one side's literal text (root ping6 -i -1 is the illegal
# class; see irule6). -W 1 (minimum wait) drops the reply
# line and the out-of-wait suffix: whether a sub-ms loopback reply beats
# a 1 ms wait is timing, not behavior.
set -u
P=${PING:-/sbin/ping}
P6=${PING6:-/sbin/ping6}
mode=${1:-check}

norm() {
	awk '
	{
		line = $0
		gsub(/time=[0-9.]+ ms/, "time=N ms", line)
		gsub(/time<[0-9.]+ ms/, "time<N ms", line)
		gsub(/icmp_id=[0-9]+/, "icmp_id=N", line)
		gsub(/^[0-9][0-9]:[0-9][0-9]:[0-9][0-9]\.[0-9]+ /, "TIME ", line)
		if (line ~ /^round-trip min\/avg\/max\/std-?dev = /)
			line = "round-trip min/avg/max/stddev = N/N/N/N ms"
		gsub(/[0-9]+ packets transmitted, [0-9]+ packets received, \+[0-9]+ duplicates, [0-9.]+% packet loss/,
		    "N packets transmitted, N packets received, +N duplicates, N% packet loss", line)
		gsub(/[0-9]+ packets transmitted, [0-9]+ packets received, [0-9.]+% packet loss/,
		    "N packets transmitted, N packets received, N% packet loss", line)
		gsub(/, [0-9]+ packets out of wait time/, ", N packets out of wait time", line)
		if (line ~ /^[0-9]+ bytes (from|to) /)
			gsub(/icmp_seq=[0-9]+/, "icmp_seq=N", line)
		print line
	}'
}

if command -v timeout >/dev/null 2>&1; then
	TO="timeout 30"
else
	TO=""
fi

run() {
	bin=$1; shift
	echo "## $(basename "$bin") $*"
	out=$($TO "$bin" "$@" 2>&1)
	rc=$?
	printf '%s\n' "$out" | norm
	echo "## rc=$rc"
}

# -W 1 minimum wait: canonicalize the reply-vs-wait race away (see header).
run_wmin() {
	echo "## ping -c 1 -W 1 127.0.0.1"
	out=$($TO "$P" -c 1 -W 1 127.0.0.1 2>&1)
	rc=$?
	printf '%s\n' "$out" | awk '/bytes from/ { next } { print }' |
		norm | sed 's/, [0-9]* packets out of wait time//'
	echo "## rc=$rc"
}

# -i below the 0.002s minimum: denial applies only to non-root.
irule4() {
	echo "## ping -c 1 -i $1 127.0.0.1 (irule)"
	out=$($TO "$P" -c 1 -i "$1" 127.0.0.1 2>&1)
	rc=$?
	obs=bad
	case "$out" in
	*"interval too short"*) [ "$rc" = 77 ] && obs=denied ;;
	*"1 packets received"*) [ "$rc" = 0 ] && obs=allowed ;;
	esac
	if [ "$(id -u)" = 0 ]; then exp=allowed; else exp=denied; fi
	if [ "$obs" = "$exp" ]; then
		echo "IRULE ok"
	else
		echo "IRULE BAD exp=$exp obs=$obs rc=$rc"
		printf '%s\n' "$out" | norm
	fi
}

irule6() {
	echo "## ping6 -c 1 -i $1 ::1 (irule)"
	out=$($TO "$P6" -c 1 -i "$1" ::1 2>&1)
	rc=$?
	obs=bad
	case "$out" in
	*"only root may use interval < 0.002s"*) [ "$rc" = 1 ] && obs=denied ;;
	*"illegal timing interval"*) [ "$rc" = 1 ] && obs=illegal ;;
	*"1 packets received"*) [ "$rc" = 0 ] && obs=allowed ;;
	esac
	if [ "$(id -u)" = 0 ]; then
		# Root -i -1: negative tv_sec is rejected as illegal (the
		# host is non-root, so only the denied class is host-pinned;
		# guest warm r1 showed this class, ping6.c tv_sec check).
		if [ "$1" = "-1" ] && [ "$obs" = illegal ]; then obs=allowed; fi
		exp=allowed
	else
		exp=denied
	fi
	if [ "$obs" = "$exp" ]; then
		echo "IRULE ok"
	else
		echo "IRULE BAD exp=$exp obs=$obs rc=$rc"
		printf '%s\n' "$out" | norm
	fi
}

emit() {
	run "$P" -c 0 127.0.0.1
	run "$P" -c -1 127.0.0.1
	run "$P" -c 1 -t 0 127.0.0.1
	run "$P" -c 1 -t -1 127.0.0.1
	run "$P" -c 1 -t 1 127.0.0.1
	run "$P" -c 2 127.0.0.1
	run "$P" -c 1 -W 0 127.0.0.1
	run_wmin
	run "$P" -c 1 -W -1 127.0.0.1
	run "$P" -c 1 -W 500 192.0.2.1
	run "$P" -c 1 -W 100 localhost
	run "$P" -c 1 127.0.0.1 extra
	run "$P" -c 1 --apple-print-id 127.0.0.1
	run "$P" -c 1 --apple-print-req 127.0.0.1
	run "$P" -c 1 --apple-time 127.0.0.1
	irule4 0
	irule4 0.001
	irule4 -1
	run "$P" -c 1 -i 0.002 127.0.0.1
	run "$P" -c 1 -i 0.01 127.0.0.1
	run "$P" -c 1 -i 0.1 127.0.0.1
	run "$P6" -c 0 ::1
	run "$P6" -c -1 ::1
	run "$P6" -c 2 ::1
	run "$P6" -c 1 -t 0 ::1
	run "$P6" -c 1 -W 0 ::1
	run "$P6" -c 1 -w 0 ::1
	run "$P6" -c 1 -B lo0 ::1
	run "$P6" -c 1 -B nosuch0 ::1
	run "$P6" -c 1 --apple-print-id ::1
	run "$P6" -c 1 --apple-print-req ::1
	run "$P6" -c 1 --apple-time ::1
	run "$P6" -c 1 --apple-connect ::1
	run "$P6" -c 1 nosuch.invalid
	irule6 0
	irule6 0.001
	irule6 -1
	run "$P6" -c 1 -i 0.002 ::1
	run "$P6" -c 1 -i 0.01 ::1
}

if [ "$mode" = gen ]; then
	emit
	exit 0
fi

G=${B99_GOLDEN:-}
if [ -z "$G" ]; then
	for c in /usr/local/share/B99/B99-ping-golden.txt "$(dirname "$0")/B99-ping-golden.txt"; do
		if [ -f "$c" ]; then G=$c; break; fi
	done
fi
[ -n "$G" ] || { echo "B99-PING-GATE FAIL no golden" >&2; exit 1; }

T=$(mktemp "${TMPDIR:-/tmp}/b99.XXXXXX")
D=$(mktemp "${TMPDIR:-/tmp}/b99d.XXXXXX")
trap 'rm -f "$T" "$D"' EXIT
emit > "$T"
if diff -u "$G" "$T" > "$D" 2>&1; then
	echo "B99-PING-GATE PASS"
else
	echo "B99-PING-GATE FAIL (see diff)"
	head -60 "$D"
	exit 1
fi
