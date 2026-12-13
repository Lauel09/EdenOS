#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
OUT=$ROOT/out/B13/certs
REPOS=$ROOT/out/B13/repos
mkdir -p "$OUT/ca-db/newcerts" "$REPOS"
cd "$OUT"
if [ ! -f ca.key ]; then
    openssl genpkey -algorithm RSA -pkeyopt rsa_keygen_bits:2048 -out ca.key 2>/dev/null
    openssl req -new -x509 -key ca.key -out ca.pem -days 3650 -subj "/CN=B13 Test CA/O=EdenOS" \
        -addext basicConstraints=critical,CA:TRUE -addext keyUsage=critical,keyCertSign,cRLSign 2>/dev/null
    openssl x509 -in ca.pem -outform DER -out ca.der 2>/dev/null
fi
cat > leaf.ext <<'EOF'
[leaf]
basicConstraints=critical,CA:FALSE
keyUsage=critical,digitalSignature,keyEncipherment
extendedKeyUsage=serverAuth
subjectAltName=IP:127.0.0.1,IP:10.0.2.2,DNS:localhost
[wronghost]
basicConstraints=critical,CA:FALSE
keyUsage=critical,digitalSignature,keyEncipherment
extendedKeyUsage=serverAuth
subjectAltName=DNS:wrong.example
EOF
for name in good wronghost expired; do
    if [ ! -f $name.key ]; then
        openssl genpkey -algorithm RSA -pkeyopt rsa_keygen_bits:2048 -out $name.key 2>/dev/null
        openssl req -new -key $name.key -out $name.csr -subj "/CN=localhost" 2>/dev/null
    fi
done
: > ca-db/index.txt
printf '1000\n' > ca-db/serial
cat > ca.cnf <<EOF
[ca]
default_ca = CA_default
[CA_default]
dir = $OUT/ca-db
database = \$dir/index.txt
serial = \$dir/serial
new_certs_dir = \$dir/newcerts
certificate = $OUT/ca.pem
private_key = $OUT/ca.key
default_md = sha256
policy = policy_any
unique_subject = no
copy_extensions = copy
[policy_any]
commonName = supplied
EOF
if [ ! -f good.pem ]; then
    openssl ca -batch -config ca.cnf -in good.csr -out good.pem -days 397 -extfile leaf.ext -extensions leaf 2>/dev/null
fi
if [ ! -f wronghost.pem ]; then
    openssl ca -batch -config ca.cnf -in wronghost.csr -out wronghost.pem -days 397 -extfile leaf.ext -extensions wronghost 2>/dev/null
fi
if [ ! -f expired.pem ]; then
    openssl ca -batch -config ca.cnf -in expired.csr -out expired.pem -startdate 20190101000000Z -enddate 20200101000000Z -extfile leaf.ext -extensions leaf 2>/dev/null
fi
for name in good wronghost expired; do
    cat $name.pem $name.key > $name.chain.pem
done
if [ ! -f selfsigned.key ]; then
    openssl genpkey -algorithm RSA -pkeyopt rsa_keygen_bits:2048 -out selfsigned.key 2>/dev/null
    openssl req -new -x509 -key selfsigned.key -out selfsigned.pem -days 3650 -subj "/CN=localhost" \
        -addext subjectAltName=IP:127.0.0.1,IP:10.0.2.2,DNS:localhost \
        -addext basicConstraints=critical,CA:FALSE \
        -addext keyUsage=critical,digitalSignature,keyEncipherment \
        -addext extendedKeyUsage=serverAuth 2>/dev/null
    cat selfsigned.pem selfsigned.key > selfsigned.chain.pem
fi
if [ ! -d "$REPOS/repo.git" ]; then
    W="$OUT/workrepo"
    rm -rf "$W"
    mkdir -p "$W"
    (
        cd "$W"
        git init -q -b main .
        printf 'b13 repo\n' > a.txt
        git add a.txt
        GIT_AUTHOR_DATE='2026-01-01T00:00:00Z' GIT_COMMITTER_DATE='2026-01-01T00:00:00Z' \
        GIT_AUTHOR_NAME=B13 GIT_AUTHOR_EMAIL=b13@ravyn.os \
        GIT_COMMITTER_NAME=B13 GIT_COMMITTER_EMAIL=b13@ravyn.os \
        git commit -q -m b13repo
        git clone -q --bare . "$REPOS/repo.git"
    )
    rm -rf "$W"
fi
cat /etc/ssl/cert.pem ca.pem > "$ROOT/out/B13/cert-bundle.pem"
for name in good wronghost expired selfsigned; do
    printf 'B13-CERT %s ' "$name"
    openssl x509 -in $name.pem -noout -subject -dates 2>/dev/null | tr '\n' ' '
    echo
done
echo B13-GENCERTS-OK
