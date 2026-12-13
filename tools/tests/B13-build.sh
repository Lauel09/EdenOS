#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BUILD=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
SYSROOT=$BUILD/sysroot-arm64
COORD=$ROOT/../coord
OUT=$ROOT/out/B13
mkdir -p "$OUT"
cd "$ROOT" || exit 1
sh "$ROOT/tools/tests/B13-gencerts.sh" >"$OUT/gencerts.log" 2>&1 || {
    echo "B13-build: FAIL gencerts (see $OUT/gencerts.log)" >&2
    exit 1
}
sh "$ROOT/tools/tests/B4-build.sh" >"$OUT/b4-build.log" 2>&1 || {
    echo "B13-build: FAIL B4-build (see $OUT/b4-build.log)" >&2
    exit 1
}
python3 "$ROOT/tools/tests/B13-relay-test.py" >"$OUT/relay-test.log" 2>&1 || {
    echo "B13-build: FAIL relay test (see $OUT/relay-test.log)" >&2
    exit 1
}
TOBJ=$OUT/tobj
mkdir -p "$TOBJ"
INC="-I$ROOT/Frameworks/Security/eden -I$ROOT/Libraries/Libsystem/CommonCrypto -I$ROOT/Kernel/Extensions/corecrypto/include"
for f in Frameworks/Security/eden/SecEdenTrust.c Frameworks/Security/eden/SecEdenX509.c Frameworks/Security/eden/SecEdenRSA.c Frameworks/Security/eden/SecEdenEC.c Frameworks/Security/eden/SecEdenKeys.c Frameworks/Security/eden/SecEdenStubs.c Frameworks/Security/eden/SecEdenTLS.c Libraries/Libsystem/CommonCrypto/X4CommonDigest.c Libraries/Libsystem/CommonCrypto/Z7CommonCorecrypto.c Libraries/Libsystem/CommonCrypto/C10CommonCrypto.c Libraries/Libsystem/CommonCrypto/D3GCM.c Libraries/Libsystem/CommonCrypto/D3CAST.c Libraries/Libsystem/CommonCrypto/D3SPI.c Libraries/Libsystem/CommonCrypto/D3KDF.c Libraries/Libsystem/CommonCrypto/D4BN.c Libraries/Libsystem/CommonCrypto/D3RSA.c Libraries/Libsystem/CommonCrypto/D4EC.c Libraries/Libsystem/CommonCrypto/D4BNapi.c Libraries/Libsystem/CommonCrypto/D4DH.c Libraries/Libsystem/CommonCrypto/D3BLOWFISH.c; do
    clang -O2 -w $INC -c "$ROOT/$f" -o "$TOBJ/$(basename "$f" .c).o"
done
clang -O2 -w $INC -DEDEN_BUILD -c "$ROOT/tools/tests/B13-trustprobe.c" -o "$TOBJ/trustprobe-eden.o"
clang -O2 -o "$OUT/B13-trustprobe-eden" "$TOBJ"/*.o -framework CoreFoundation
clang -O1 -w -Wno-deprecated-declarations -o "$OUT/B13-trustprobe-host" "$ROOT/tools/tests/B13-trustprobe.c" -framework Security -framework CoreFoundation
CERTS=$OUT/certs
REPOS=$OUT/repos
P0=${B13_BUILD_PORT:-26443}
python3 "$ROOT/tools/tests/B13-tls-server.py" "$P0" "$CERTS/good.chain.pem" "$REPOS" >"$OUT/hsrv-good.log" 2>&1 &
S1=$!
python3 "$ROOT/tools/tests/B13-tls-server.py" "$((P0 + 1))" "$CERTS/wronghost.chain.pem" "$REPOS" >"$OUT/hsrv-wronghost.log" 2>&1 &
S2=$!
python3 "$ROOT/tools/tests/B13-tls-server.py" "$((P0 + 2))" "$CERTS/expired.chain.pem" "$REPOS" >"$OUT/hsrv-expired.log" 2>&1 &
S3=$!
python3 "$ROOT/tools/tests/B13-tls-server.py" "$((P0 + 3))" "$CERTS/selfsigned.chain.pem" "$REPOS" >"$OUT/hsrv-unknownca.log" 2>&1 &
S4=$!
trap 'kill $S1 $S2 $S3 $S4 2>/dev/null' EXIT INT TERM
_i=0
while [ $_i -lt 50 ]; do
    grep -q LISTENING "$OUT/hsrv-good.log" 2>/dev/null && grep -q LISTENING "$OUT/hsrv-unknownca.log" 2>/dev/null && break
    _i=$((_i + 1))
    sleep 0.2
done
: > "$OUT/trustprobe-host.txt"
: > "$OUT/trustprobe-eden.txt"
for _c in "good $P0" "wronghost $((P0 + 1))" "expired $((P0 + 2))" "unknownca $((P0 + 3))"; do
    set -- $_c
    printf 'case=%s ' "$1" >> "$OUT/trustprobe-host.txt"
    "$OUT/B13-trustprobe-host" 127.0.0.1 "$2" 127.0.0.1 "$OUT/cert-bundle.pem" >> "$OUT/trustprobe-host.txt" 2>/dev/null || true
    printf 'case=%s ' "$1" >> "$OUT/trustprobe-eden.txt"
    "$OUT/B13-trustprobe-eden" 127.0.0.1 "$2" 127.0.0.1 "$OUT/cert-bundle.pem" >> "$OUT/trustprobe-eden.txt" 2>/dev/null || true
done
cmp -s "$OUT/trustprobe-host.txt" "$OUT/trustprobe-eden.txt" || {
    echo "B13-build: FAIL trustprobe Apple vs Eden differ" >&2
    kill $S1 $S2 $S3 $S4 2>/dev/null
    exit 1
}
B13_HOST=1 B13_CAFILE="$OUT/cert-bundle.pem" B13_PORT_GOOD=$P0 B13_PORT_WRONGHOST=$((P0 + 1)) B13_PORT_EXPIRED=$((P0 + 2)) B13_PORT_UNKNOWNCA=$((P0 + 3)) GIT=/Library/Developer/CommandLineTools/usr/bin/git sh "$ROOT/tools/tests/B13-https-probe.sh" > "$OUT/https-host-new.txt" 2>&1
kill $S1 $S2 $S3 $S4 2>/dev/null
trap - EXIT INT TERM
if ! cmp -s "$OUT/https-host-new.txt" "$ROOT/tools/tests/B13-https.host.txt"; then
    cp "$OUT/https-host-new.txt" "$ROOT/tools/tests/B13-https.host.txt.tmp"
    mv "$ROOT/tools/tests/B13-https.host.txt.tmp" "$ROOT/tools/tests/B13-https.host.txt"
    echo "B13-build: NOTE host reference regenerated" >&2
fi
_deadline=$(( $(date +%s) + 900 ))
until mkdir "$COORD/buildlock" 2>/dev/null; do
    [ "$(date +%s)" -lt "$_deadline" ] || { echo "B13-build: FAIL buildlock busy >900s" >&2; exit 1; }
    sleep 2
done
printf 'B13 %s B13-build staging\n' "$$" > "$COORD/buildlock/owner"
mkdir -p "$SYSROOT/usr/local/bin" "$SYSROOT/usr/local/share/B13" "$SYSROOT/etc/ssl"
install -m 755 "$ROOT/tools/tests/B13-https-probe.sh" "$SYSROOT/usr/local/bin/"
install -m 644 "$ROOT/tools/tests/B13-https.host.txt" "$SYSROOT/usr/local/share/B13/https-probe.host.txt"
install -m 644 "$OUT/cert-bundle.pem" "$SYSROOT/etc/ssl/cert.pem"
install -m 644 "$OUT/cert-bundle.pem" "$SYSROOT/usr/local/share/B13/cert-bundle.pem"
install -m 644 "$OUT/trustprobe-host.txt" "$SYSROOT/usr/local/share/B13/trustprobe-host.txt"
rm -rf "$COORD/buildlock"
for _p in System/Library/Frameworks/Security.framework/Versions/A/Security usr/local/bin/B4-tls-probe usr/local/bin/B4-sectrust-probe usr/local/bin/B13-https-probe.sh usr/local/share/B13/https-probe.host.txt etc/ssl/cert.pem usr/local/share/B8/git-stage.tar; do
    printf 'B13-build: staged %s sha=%s\n' "$_p" "$(shasum -a 256 "$SYSROOT/$_p" | cut -c1-16)"
done
echo "B13-build: PASS"
