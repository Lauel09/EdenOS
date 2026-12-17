#!/bin/sh
set -eu
export PATH="/opt/homebrew/bin:/usr/local/bin:$PATH"
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
BASE=$(CDPATH= cd -- "$ROOT/.." && pwd)
OUT="$BASE/out/HB-L3-net"
CERTS="$OUT/certs"
SDK="$BASE/build/Developer/Platforms/ravynOS.platform/Developer/SDKs/ravynOS-arm64.sdk"
SYSROOT="$BASE/build/sysroot-arm64"
mkdir -p "$CERTS" "$OUT/stage"

if [ ! -s "$CERTS/expired.pem" ]; then
	rm -rf "$CERTS"/*
	mkdir -p "$CERTS/newcerts"
	: > "$CERTS/index.txt"
	echo "1000" > "$CERTS/serial"
	openssl req -x509 -newkey rsa:2048 -sha256 -nodes -keyout "$CERTS/ca.key" -out "$CERTS/ca.pem" \
		-days 3650 -subj "/CN=Eden HB-L3 Test CA" \
		-addext "basicConstraints=critical,CA:TRUE" -addext "keyUsage=critical,keyCertSign,cRLSign" 2>/dev/null
	cat > "$CERTS/ca.cnf" << EOF
[ca]
default_ca = CA_default
[CA_default]
dir = $CERTS
database = \$dir/index.txt
new_certs_dir = \$dir/newcerts
certificate = \$dir/ca.pem
serial = \$dir/serial
private_key = \$dir/ca.key
default_md = sha256
policy = policy_any
unique_subject = no
[policy_any]
commonName = supplied
[ext_valid]
basicConstraints = critical,CA:FALSE
keyUsage = critical,digitalSignature,keyEncipherment
extendedKeyUsage = serverAuth
subjectAltName = DNS:localhost
[ext_wrong]
basicConstraints = critical,CA:FALSE
keyUsage = critical,digitalSignature,keyEncipherment
extendedKeyUsage = serverAuth
subjectAltName = DNS:wrong.eden.test
EOF
	openssl req -newkey rsa:2048 -sha256 -nodes -keyout "$CERTS/valid.key" -out "$CERTS/valid.csr" -subj "/CN=localhost" 2>/dev/null
	openssl ca -batch -config "$CERTS/ca.cnf" -extensions ext_valid -days 365 -in "$CERTS/valid.csr" -out "$CERTS/valid.pem" 2>/dev/null
	openssl req -newkey rsa:2048 -sha256 -nodes -keyout "$CERTS/wronghost.key" -out "$CERTS/wronghost.csr" -subj "/CN=wrong.eden.test" 2>/dev/null
	openssl ca -batch -config "$CERTS/ca.cnf" -extensions ext_wrong -days 365 -in "$CERTS/wronghost.csr" -out "$CERTS/wronghost.pem" 2>/dev/null
	openssl req -newkey rsa:2048 -sha256 -nodes -keyout "$CERTS/expired.key" -out "$CERTS/expired.csr" -subj "/CN=localhost" 2>/dev/null
	openssl ca -batch -config "$CERTS/ca.cnf" -extensions ext_valid -startdate 20200101000000Z -enddate 20201231235959Z -in "$CERTS/expired.csr" -out "$CERTS/expired.pem" 2>/dev/null
	openssl req -x509 -newkey rsa:2048 -sha256 -nodes -keyout "$CERTS/untrusted.key" -out "$CERTS/untrusted.pem" \
		-days 365 -subj "/CN=localhost" \
		-addext "basicConstraints=critical,CA:FALSE" -addext "keyUsage=critical,digitalSignature,keyEncipherment" \
		-addext "extendedKeyUsage=serverAuth" -addext "subjectAltName=DNS:localhost" 2>/dev/null
fi

xcrun clang -arch arm64 -O2 -fobjc-arc -mmacosx-version-min=11.0 \
	"$HERE/HB-L3-net-probe.m" -o "$OUT/stage/HB-L3-net-probe" \
	-framework Network -framework Foundation -framework Security

xcrun clang -arch arm64 -O2 --sysroot="$SDK" -mmacos-version-min=10.15 \
	"$HERE/HB-L3-net-tlsserv.c" -o "$OUT/stage/HB-L3-net-tlsserv"

cat "$SYSROOT/etc/ssl/cert.pem" "$CERTS/ca.pem" > "$OUT/stage/cert-with-testca.pem"

cat > "$OUT/stage/HB-L3-net-guest.sh" << 'EOF'
#!/bin/sh
set -u
D=/usr/local/share/HB-L3-net
S=/usr/local/bin/HB-L3-net-tlsserv
P=/usr/local/bin/HB-L3-net-probe
$S 18443 "$D/valid.pem" "$D/valid.key" > /tmp/s1.log 2>&1 &
PID1=$!
$S 18444 "$D/wronghost.pem" "$D/wronghost.key" > /tmp/s2.log 2>&1 &
PID2=$!
$S 18445 "$D/expired.pem" "$D/expired.key" > /tmp/s3.log 2>&1 &
PID3=$!
$S 18446 "$D/untrusted.pem" "$D/untrusted.key" > /tmp/s4.log 2>&1 &
PID4=$!
i=0
while [ $i -lt 50 ]; do
	if grep -q LISTENING /tmp/s1.log 2>/dev/null && grep -q LISTENING /tmp/s2.log 2>/dev/null && grep -q LISTENING /tmp/s3.log 2>/dev/null && grep -q LISTENING /tmp/s4.log 2>/dev/null; then
		break
	fi
	sleep 0.1
	i=$((i + 1))
done
"$P" 18443 18444 18445 18446 https://example.com/
RC=$?
kill $PID1 $PID2 $PID3 $PID4 2>/dev/null || true
exit $RC
EOF
chmod +x "$OUT/stage/HB-L3-net-guest.sh"

sha() { shasum -a 256 "$1" | awk '{print $1}'; }

REQ="$BASE/fleet/test-requests/HB-L3-net.md"
cat > "$REQ" << EOF
# HB-L3-net: Network.framework + CFNetwork + NSURLSession TLS 1.3 + SecTrust gate

\`\`\`req
ready: yes
mode: net
warm: no
timeout_s: 600
artifacts:
  usr/lib/system/libsystem_network.dylib $(sha "$SYSROOT/usr/lib/system/libsystem_network.dylib")
  System/Library/Frameworks/Network.framework/Versions/A/Network $(sha "$SYSROOT/System/Library/Frameworks/Network.framework/Versions/A/Network")
  System/Library/Frameworks/Network.framework/Network $(sha "$SYSROOT/System/Library/Frameworks/Network.framework/Versions/A/Network") $SYSROOT/System/Library/Frameworks/Network.framework/Versions/A/Network
  System/Library/Frameworks/CFNetwork.framework/Versions/A/CFNetwork $(sha "$SYSROOT/System/Library/Frameworks/CFNetwork.framework/Versions/A/CFNetwork")
  System/Library/Frameworks/Security.framework/Versions/A/Security $(sha "$SYSROOT/System/Library/Frameworks/Security.framework/Versions/A/Security")
  etc/ssl/cert.pem $(sha "$OUT/stage/cert-with-testca.pem") $OUT/stage/cert-with-testca.pem
  usr/local/bin/HB-L3-net-probe $(sha "$OUT/stage/HB-L3-net-probe") $OUT/stage/HB-L3-net-probe
  usr/local/bin/HB-L3-net-tlsserv $(sha "$OUT/stage/HB-L3-net-tlsserv") $OUT/stage/HB-L3-net-tlsserv
  usr/local/bin/HB-L3-net-guest.sh $(sha "$OUT/stage/HB-L3-net-guest.sh") $OUT/stage/HB-L3-net-guest.sh
  usr/local/share/HB-L3-net/valid.pem $(sha "$CERTS/valid.pem") $CERTS/valid.pem
  usr/local/share/HB-L3-net/valid.key $(sha "$CERTS/valid.key") $CERTS/valid.key
  usr/local/share/HB-L3-net/wronghost.pem $(sha "$CERTS/wronghost.pem") $CERTS/wronghost.pem
  usr/local/share/HB-L3-net/wronghost.key $(sha "$CERTS/wronghost.key") $CERTS/wronghost.key
  usr/local/share/HB-L3-net/expired.pem $(sha "$CERTS/expired.pem") $CERTS/expired.pem
  usr/local/share/HB-L3-net/expired.key $(sha "$CERTS/expired.key") $CERTS/expired.key
  usr/local/share/HB-L3-net/untrusted.pem $(sha "$CERTS/untrusted.pem") $CERTS/untrusted.pem
  usr/local/share/HB-L3-net/untrusted.key $(sha "$CERTS/untrusted.key") $CERTS/untrusted.key
probes:
  /usr/local/bin/HB-L3-net-guest.sh => HB-L3-NET-GATE ALL-PASS
\`\`\`
EOF

echo "HB-L3-NET-GATE STAGED req=$REQ"
if [ "${1:-}" = "--run" ]; then
	exec "$ROOT/tools/tests/req-run.sh" HB-L3-net --force
elif [ "${1:-}" = "--dry" ]; then
	exec "$ROOT/tools/tests/req-run.sh" HB-L3-net --dry --force
fi
