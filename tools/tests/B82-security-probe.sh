#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# B82 probe: differential security(1) find-certificate behavior.
#   host:  sh B82-security-probe.sh host   (macOS reference)
#   guest: sh B82-security-probe.sh        (EdenOS gate)
set -u
LC_ALL=C
LANG=C
export LC_ALL LANG
MODE=${1:-guest}
SEC=${SEC:-/usr/bin/security}
CA=${CA:-/etc/ssl/cert.pem}
HOST=0
[ "$MODE" = host ] && HOST=1
FAILS=0
T=${TMPDIR:-/tmp}/b82-probe-$$
mkdir -p "$T" || exit 1
trap 'rm -rf "$T"' EXIT

check() {
	_tag=$1
	_ok=$2
	shift 2
	if [ "$_ok" = 1 ]; then
		echo "B82-PROBE CHECK $_tag PASS"
	else
		echo "B82-PROBE CHECK $_tag FAIL $*"
		FAILS=$((FAILS + 1))
	fi
}

has() { printf '%s\n' "$1" | grep -q "$2"; }
pem_count() { grep -c -- '-----BEGIN CERTIFICATE-----' "$1" 2>/dev/null || true; }
pem_balanced() {
	[ "$(pem_count "$1")" = "$(grep -c -- '-----END CERTIFICATE-----' "$1" 2>/dev/null || true)" ]
}

out=$("$SEC" -h 2>&1); rc=$?
check top-h "$([ "$rc" -eq 0 ] && has "$out" find-certificate && echo 1 || echo 0)" "rc=$rc"

out=$("$SEC" help 2>&1); rc=$?
check help "$([ "$rc" -eq 0 ] && has "$out" find-certificate && echo 1 || echo 0)" "rc=$rc"

err=$("$SEC" find-certificate -h 2>&1 >/dev/null); rc=$?
check find-h "$([ "$rc" -eq 2 ] && has "$err" 'Usage: find-certificate' && echo 1 || echo 0)" "rc=$rc"

err=$("$SEC" b82-nope 2>&1 >/dev/null); rc=$?
check unknown-cmd "$([ "$rc" -eq 1 ] && has "$err" 'unknown command "b82-nope"' && echo 1 || echo 0)" "rc=$rc err=$err"

err=$("$SEC" find-certificate -q "$CA" 2>&1 >/dev/null); rc=$?
check illegal-opt "$([ "$rc" -eq 2 ] && has "$err" 'illegal option' && echo 1 || echo 0)" "rc=$rc err=$err"

want=$(pem_count "$CA")

"$SEC" find-certificate -a -p "$CA" >"$T/a.out" 2>"$T/a.err"; rc=$?
if [ "$HOST" = 1 ]; then
	echo "B82-PROBE EXTENSION pem-a host-rc=$rc host-n=$(pem_count "$T/a.out") (EdenOS reads PEM bundles directly)"
else
	check pem-a "$([ "$rc" -eq 0 ] && [ "$(pem_count "$T/a.out")" = "$want" ] && [ "$want" -gt 0 ] && pem_balanced "$T/a.out" && echo 1 || echo 0)" "rc=$rc n=$(pem_count "$T/a.out") want=$want"
fi

"$SEC" find-certificate -p -a "$CA" >"$T/b.out" 2>/dev/null; rc=$?
if [ "$HOST" = 1 ]; then
	echo "B82-PROBE EXTENSION pem-order host-rc=$rc host-n=$(pem_count "$T/b.out")"
else
	check pem-order "$([ "$rc" -eq 0 ] && cmp -s "$T/a.out" "$T/b.out" && echo 1 || echo 0)" "rc=$rc"
fi

"$SEC" find-certificate -a -p /System/Library/Keychains/SystemRootCertificates.keychain >"$T/k.out" 2>/dev/null; rc=$?
if [ "$HOST" = 1 ]; then
	check keychain-root "$([ "$rc" -eq 0 ] && pem_balanced "$T/k.out" && echo 1 || echo 0)" "rc=$rc n=$(pem_count "$T/k.out")"
else
	check keychain-root "$([ "$rc" -eq 0 ] && [ "$(pem_count "$T/k.out")" = "$want" ] && echo 1 || echo 0)" "rc=$rc n=$(pem_count "$T/k.out") want=$want"
fi

"$SEC" find-certificate -a -p /Library/Keychains/System.keychain /System/Library/Keychains/SystemRootCertificates.keychain >"$T/kk.out" 2>/dev/null; rc=$?
if [ "$HOST" = 1 ]; then
	check keychain-both "$([ "$rc" -eq 0 ] && pem_balanced "$T/kk.out" && echo 1 || echo 0)" "rc=$rc n=$(pem_count "$T/kk.out")"
else
	check keychain-both "$([ "$rc" -eq 0 ] && [ "$(pem_count "$T/kk.out")" = "$want" ] && echo 1 || echo 0)" "rc=$rc n=$(pem_count "$T/kk.out") want=$want"
fi

"$SEC" find-certificate -p "$CA" >"$T/one.out" 2>/dev/null; rc=$?
if [ "$HOST" = 1 ]; then
	echo "B82-PROBE EXTENSION single host-rc=$rc host-n=$(pem_count "$T/one.out") (macOS needs -a for a missing keychain item)"
else
	check single "$([ "$rc" -eq 0 ] && [ "$(pem_count "$T/one.out")" -eq 1 ] && echo 1 || echo 0)" "rc=$rc n=$(pem_count "$T/one.out")"
fi

if [ "$HOST" = 1 ] && [ "$(pem_count "$T/a.out")" -eq 0 ] && [ "$want" -gt 0 ]; then
	echo "B82-PROBE FREEDOM pem-file host=0 bundle=$want (macOS treats a PEM file as a keychain; EdenOS reads it)"
fi

awk '/-----BEGIN CERTIFICATE-----/{p=1} p{print} /-----END CERTIFICATE-----/{exit}' "$CA" >"$T/one-cert.pem"
echo "not a cert" >"$T/bad.pem"

err=$("$SEC" verify-cert -h 2>&1 >/dev/null); rc=$?
check verify-h "$([ "$rc" -eq 2 ] && has "$err" 'Usage: verify-cert' && echo 1 || echo 0)" "rc=$rc"

err=$("$SEC" verify-cert -l -L -c "$T/missing.pem" -p ssl -R offline 2>&1); rc=$?
check verify-missing "$([ "$rc" -ne 0 ] && has "$err" 'Error reading file' && echo 1 || echo 0)" "rc=$rc"

err=$("$SEC" verify-cert -l -L -c "$T/bad.pem" -p ssl -R offline 2>&1); rc=$?
check verify-bad "$([ "$rc" -ne 0 ] && has "$err" 'Unknown format' && echo 1 || echo 0)" "rc=$rc"

out=$("$SEC" verify-cert -l -L -c "$T/one-cert.pem" -p basic -R offline 2>&1); rc=$?
if [ "$HOST" = 1 ]; then
	echo "B82-PROBE EXTENSION verify-valid host-rc=$rc (EdenOS verifies valid PEM under FREEDOM)"
else
	check verify-valid "$([ "$rc" -eq 0 ] && has "$out" 'certificate verification successful' && echo 1 || echo 0)" "rc=$rc out=$out"
fi

if [ "$FAILS" -eq 0 ]; then
	echo "B82-PROBE PASS"
	exit 0
fi
echo "B82-PROBE FAIL fails=$FAILS"
exit 1
