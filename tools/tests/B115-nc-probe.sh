#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# B115 probe: nc(1) connect reporting (-z/-v messages, silent failures,
# getaddrinfo/port diagnostics), listen-mode verbosity and -k keep-listening,
# data copy. Golden: two identical host runs of `gen`.
set -u
N=${NC:-/usr/bin/nc}
mode=${1:-check}
PORT=27996

T=$(mktemp -d "${TMPDIR:-/tmp}/b115.XXXXXX")
LPID=
cleanup() {
	[ -n "$LPID" ] && kill "$LPID" 2>/dev/null
	rm -rf "$T"
}
trap cleanup EXIT INT TERM

start_once() {
	"$N" -l "$PORT" </dev/null >"$1" 2>/dev/null &
	LPID=$!
}

stop_once() {
	[ -n "$LPID" ] && kill "$LPID" 2>/dev/null
	wait "$LPID" 2>/dev/null
	LPID=
}

cap_open() {
	echo "## nc $*"
	i=0
	rc=1
	while [ $i -lt 100 ]; do
		start_once "$T/lout"
		"$N" "$@" </dev/null >"$T/cout" 2>"$T/cerr"
		rc=$?
		stop_once
		[ $rc -eq 0 ] && break
		i=$((i + 1))
	done
	echo "rc=$rc"
	echo "[stdout]"
	cat "$T/cout"
	echo "[stderr]"
	cat "$T/cerr"
}

cap() {
	echo "## nc $*"
	"$N" "$@" </dev/null >"$T/cout" 2>"$T/cerr"
	echo "rc=$?"
	echo "[stdout]"
	cat "$T/cout"
	echo "[stderr]"
	cat "$T/cerr"
}

emit() {
	echo "## open port $PORT"
	cap_open -z 127.0.0.1 "$PORT"
	cap_open -z -v 127.0.0.1 "$PORT"
	cap_open -v 127.0.0.1 "$PORT"
	cap_open 127.0.0.1 "$PORT"
	echo "## echo"
	i=0
	erc=1
	while [ $i -lt 100 ]; do
		start_once "$T/recv"
		printf 'hello\n' | "$N" 127.0.0.1 "$PORT" >"$T/eout" 2>"$T/eerr"
		erc=$?
		stop_once
		[ $erc -eq 0 ] && grep -qx hello "$T/recv" && break
		i=$((i + 1))
	done
	echo "rc=$erc"
	echo "[recv]"
	cat "$T/recv"
	echo "[stderr]"
	cat "$T/eerr"
	echo "## closed port $PORT"
	cap -z 127.0.0.1 "$PORT"
	cap -z -v 127.0.0.1 "$PORT"
	cap 127.0.0.1 "$PORT"
	cap -v 127.0.0.1 "$PORT"
	echo "## bad arguments"
	cap 127.0.0.1 70000
	cap 127.0.0.1 0
	cap 127.0.0.1 notaport
	cap 999.1.1.1 80
	cap -l notaport
	echo "## -k keeps listening"
	i=0
	krc=1
	while [ $i -lt 100 ]; do
		"$N" -l -k "$PORT" </dev/null >"$T/kout" 2>/dev/null &
		LPID=$!
		if "$N" -z 127.0.0.1 "$PORT" >/dev/null 2>&1 &&
		    printf 'one\n' | "$N" 127.0.0.1 "$PORT" >/dev/null 2>&1; then
			"$N" -z 127.0.0.1 "$PORT" >"$T/cout" 2>"$T/cerr"
			krc=$?
			stop_once
			[ $krc -eq 0 ] && break
		else
			stop_once
		fi
		i=$((i + 1))
	done
	echo "rc=$krc"
	echo "[stdout]"
	cat "$T/cout"
	echo "[stderr]"
	cat "$T/cerr"
}

if [ "$mode" = gen ]; then
	emit
	exit 0
fi

G=${B115_NC_GOLDEN:-}
if [ -z "$G" ]; then
	for c in /usr/local/share/B115/B115-nc-golden.txt \
	    "$(dirname "$0")/B115-nc-golden.txt"; do
		if [ -f "$c" ]; then
			G=$c
			break
		fi
	done
fi
[ -n "$G" ] || { echo "B115-NC-GATE FAIL no golden" >&2; exit 1; }

emit >"$T/out" 2>&1
if diff -u "$G" "$T/out" >"$T/diff" 2>&1; then
	echo "B115-NC-GATE PASS"
	exit 0
fi
echo "B115-NC-GATE FAIL"
head -60 "$T/diff"
exit 1
