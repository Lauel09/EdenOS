#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# B25 TLS differential gate (host only): a local TLS 1.2 server, then the
# same probe built once against Apple's SecureTransport and once against the
# Eden SecureTransport/trust sources.  PASS when the outputs match, or, on a
# host whose SecureTransport/trust services are unreachable (observed -9808),
# when the Eden output matches the documented Apple semantics.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
OUT=$ROOT/out/B25
C=$OUT/certs
PORT=$(( 20000 + ($$ % 20000) ))
SPID=
mkdir -p "$C"

gen() {
	openssl req -x509 -newkey rsa:2048 -sha256 -nodes -keyout "$C/ca.key" -out "$C/ca.pem" \
		-days 3650 -subj "/CN=B25 Test CA" \
		-addext "basicConstraints=critical,CA:TRUE" -addext "keyUsage=critical,keyCertSign,cRLSign" 2>/dev/null
	openssl req -x509 -newkey rsa:2048 -sha256 -nodes -keyout "$C/wrong.key" -out "$C/wrongca.pem" \
		-days 3650 -subj "/CN=B25 Wrong CA" \
		-addext "basicConstraints=critical,CA:TRUE" -addext "keyUsage=critical,keyCertSign,cRLSign" 2>/dev/null
	openssl req -newkey rsa:2048 -sha256 -nodes -keyout "$C/srv.key" -out "$C/srv.csr" \
		-subj "/CN=localhost" 2>/dev/null
	printf 'subjectAltName=DNS:localhost\nbasicConstraints=critical,CA:FALSE\nkeyUsage=critical,digitalSignature,keyEncipherment\nextendedKeyUsage=serverAuth\n' > "$C/ext.cnf"
	openssl x509 -req -in "$C/srv.csr" -CA "$C/ca.pem" -CAkey "$C/ca.key" -CAcreateserial \
		-out "$C/srv.pem" -days 397 -sha256 -extfile "$C/ext.cnf" 2>/dev/null
	cp -f "$C/srv.pem" "$C/chain.pem"
}
[ -s "$C/chain.pem" ] && [ -s "$C/ca.pem" ] || gen

start_server() {
	python3 "$ROOT/tools/tests/B25-tls-server.py" "$PORT" "$C/chain.pem" "$C/srv.key" \
		> "$OUT/tls-server.log" 2>&1 &
	SPID=$!
	_i=0
	until grep -q LISTENING "$OUT/tls-server.log" 2>/dev/null; do
		_i=$((_i + 1))
		if [ "$_i" -gt 100 ]; then
			echo "B25-TLS FAIL server did not start (out/B25/tls-server.log)"
			exit 1
		fi
		sleep 0.1
	done
}

run() {
	start_server
	timeout 90 "$1" "$PORT" "$C/ca.pem" "$C/wrongca.pem" > "$2" 2>&1
	rc=$?
	kill "$SPID" 2>/dev/null
	wait "$SPID" 2>/dev/null
	SPID=
	echo "B25-TLS: $1 rc=$rc"
}

trap '[ -z "$SPID" ] || kill "$SPID" 2>/dev/null' EXIT
run "$OUT/B25-tlsprobe" "$OUT/B25-tlsprobe.host.txt"
run "$OUT/B25-tlsprobe.eden" "$OUT/B25-tlsprobe.eden.txt"

host_ok=0
grep -q '^tls.noverify.hs=0$' "$OUT/B25-tlsprobe.host.txt" && host_ok=1

fail=0
expect() {
	grep -q "^$1$" "$OUT/B25-tlsprobe.eden.txt" || { echo "B25-TLS FAIL eden missing: $1"; fail=1; }
}
if [ "$host_ok" = 1 ]; then
	if diff -u "$OUT/B25-tlsprobe.host.txt" "$OUT/B25-tlsprobe.eden.txt" > "$OUT/B25-tlsprobe.diff"; then
		echo "B25-TLS PASS (host differential)"
	else
		echo "B25-TLS DIFF $(grep -c '^[-+][^-+]' "$OUT/B25-tlsprobe.diff") lines (out/B25/B25-tlsprobe.diff)"
		head -40 "$OUT/B25-tlsprobe.diff"
		fail=1
	fi
else
	echo "B25-TLS: host reference unavailable: $(grep -c 'hs=-9808$' "$OUT/B25-tlsprobe.host.txt") host handshakes -9808 (macOS host trust services unreachable), checking Eden against documented Apple semantics"
	expect 'anchors.ok=1 bad=1'
	expect 'tls.noverify.connect=1'
	expect 'tls.noverify.hs=0'
	expect 'tls.noverify.write=0,18'
	expect 'tls.noverify.read=-9805,14'
	expect 'tls.noverify.data=B25-TLS-OK 18'
	expect 'tls.trustok.connect=1'
	expect 'tls.trustok.verify_on=0'
	expect 'tls.trustok.setroots=0'
	expect 'tls.trustok.hs=0'
	expect 'tls.trustbad.connect=1'
	expect 'tls.trustbad.hs=-9807'
	expect 'trust.ok.hs=0'
	expect 'trust.ok.copy=0'
	expect 'trust.ok.anchors=0'
	expect 'trust.ok.only=0'
	expect 'trust.ok.eval=0 result=4'
	expect 'trust.bad.hs=0'
	expect 'trust.bad.eval=0 result=5'
	[ "$fail" = 0 ] && echo "B25-TLS PASS (eden semantics; host differential unavailable)"
fi
[ "$fail" = 0 ] || exit 1
