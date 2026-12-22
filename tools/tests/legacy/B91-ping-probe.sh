#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# B91 probe: ping/ping6 deterministic output (usage, option parsing, error
# paths) and loopback summaries with RTT/packet counters normalized, against
# the macOS host golden. See Docs/compat/B91.md.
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
		if (line ~ /^round-trip min\/avg\/max\/std-?dev = /)
			line = "round-trip min/avg/max/stddev = N/N/N/N ms"
		gsub(/[0-9]+ packets transmitted, [0-9]+ packets received, [0-9.]+% packet loss/,
		    "N packets transmitted, N packets received, N% packet loss", line)
		gsub(/[0-9]+ packets transmitted, [0-9]+ packets received, \+[0-9]+ duplicates, [0-9.]+% packet loss/,
		    "N packets transmitted, N packets received, +N duplicates, N% packet loss", line)
		if (line ~ /^[0-9]+ bytes from /)
			sub(/icmp_seq=[0-9]+/, "icmp_seq=N", line)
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

emit() {
	run "$P"
	run "$P" -Z 127.0.0.1
	run "$P" -c x 127.0.0.1
	run "$P" -c
	run "$P" -s 70000 127.0.0.1
	run "$P" -t x 127.0.0.1
	run "$P" -W x 127.0.0.1
	run "$P" -p zz 127.0.0.1
	run "$P" -k abc 127.0.0.1
	run "$P" -K abc 127.0.0.1
	run "$P" -b nosuch0 -c 1 127.0.0.1
	run "$P" -M bogus 127.0.0.1
	run "$P" -m 300 -c 1 127.0.0.1
	run "$P" -h 100 -c 1 127.0.0.1
	run "$P" -c 3 127.0.0.1
	run "$P" -c 1 -q 127.0.0.1
	run "$P" -c 1 nosuch.invalid
	run "$P6"
	run "$P6" -c x ::1
	run "$P6" -c 3 ::1
	run "$P6" -c 1 -q ::1
	run "$P6" -c 1 nosuch.invalid
}

if [ "$mode" = gen ]; then
	emit
	exit 0
fi

G=${B91_GOLDEN:-}
if [ -z "$G" ]; then
	for c in /usr/local/share/B91/B91-ping-golden.txt "$(dirname "$0")/B91-ping-golden.txt"; do
		if [ -f "$c" ]; then G=$c; break; fi
	done
fi
[ -n "$G" ] || { echo "B91-PING-GATE FAIL no golden" >&2; exit 1; }

T=$(mktemp "${TMPDIR:-/tmp}/b91.XXXXXX")
D=$(mktemp "${TMPDIR:-/tmp}/b91d.XXXXXX")
trap 'rm -f "$T" "$D"' EXIT
emit > "$T"
if diff -u "$G" "$T" > "$D" 2>&1; then
	echo "B91-PING-GATE PASS"
else
	echo "B91-PING-GATE FAIL (see diff)"
	head -40 "$D"
	exit 1
fi
