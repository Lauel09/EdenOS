#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# B86 host(1) probe - DNS lookup CLI vs the macOS host golden.
#   host: HOSTBIN=/usr/bin/host sh B86-host-probe.sh gen > B86-host-golden.txt
#   guest gate: B86-host-probe.sh  (HOSTBIN defaults to /usr/bin/host)
#
# Only deterministic cases are pinned: argument/usage errors, invalid
# type/class, unresolvable server operands and queries sent to an explicit
# dead server (127.0.0.1), whose timeout text is identical on the host and
# in a resolver-less guest; never a live internet answer.  The verbose
# "Received" line carries runtime data (byte count,
# server address, milliseconds), so it is normalized.  argv[0] prefixes
# are normalized to "host" so the same golden works for any install path.
set -u
H=${HOSTBIN:-/usr/bin/host}
mode=${1:-check}

norm() {
	sed -e "s|^$H:|host:|" \
	    -e 's/^Received [0-9][0-9]* bytes from .*#53 in [0-9][0-9]* ms$/Received N bytes from SERVER#53 in N ms/'
}

run() {
	printf '## host %s\n' "$*"
	out=$("$H" "$@" 2>&1)
	rc=$?
	printf '%s\n' "$out" | norm
	printf '## rc=%d\n' "$rc"
}

emit() {
	run
	run -Z localhost
	run -W
	run -t
	run -t BOGUS localhost
	run -c BOGUS localhost
	run -V
	run localhost 999.1.1.1
	run localhost nonexistent.invalid
	run -t A
	run -m bogus
	run -m
	run -W 1 -T localhost 127.0.0.1
	run -W 1 localhost 127.0.0.1
	run -W 1 127.0.0.1 127.0.0.1
	run -W 1 ::1 127.0.0.1
	run -W 1 -t A localhost 127.0.0.1
	run -W 1 -t MX localhost 127.0.0.1
	run -W 1 -t PTR 127.0.0.1 127.0.0.1
	run -W 1 -i ::1 127.0.0.1
	run -W 1 -v localhost 127.0.0.1
}

if [ "$mode" = gen ]; then
	emit
	exit 0
fi

G=${B86_GOLDEN:-}
if [ -z "$G" ]; then
	for c in /usr/local/share/B86/B86-host-golden.txt \
	    "$(dirname "$0")/B86-host-golden.txt"; do
		if [ -f "$c" ]; then G=$c; break; fi
	done
fi
if [ -z "$G" ] || [ ! -f "$G" ]; then
	echo "B86-HOST-PROBE FAIL: golden not found" >&2
	exit 1
fi

T=${TMPDIR:-/tmp}/B86-host-probe.$$
mkdir -p "$T" || exit 1
trap 'rm -rf "$T"' EXIT

emit > "$T/out.txt"
n=$(grep -c '^## rc=' "$T/out.txt")
if diff -u "$G" "$T/out.txt" > "$T/diff.txt"; then
	echo "B86-HOST-GATE PASS $n/$n"
else
	echo "B86-HOST-GATE FAIL (see diff)"
	sed -n '1,120p' "$T/diff.txt"
	exit 1
fi
