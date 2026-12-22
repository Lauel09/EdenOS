#!/bin/sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
OUT=$ROOT/out/B4/certs
mkdir -p "$OUT"
cd "$OUT"
mkca() {
    name=$1; curve=$2
    openssl ecparam -name $curve -genkey -noout -out $name.key 2>/dev/null
    openssl req -new -x509 -key $name.key -out $name.pem -days 3650 -subj "/CN=$name" \
        -addext basicConstraints=critical,CA:TRUE -addext keyUsage=critical,keyCertSign,cRLSign 2>/dev/null
    openssl x509 -in $name.pem -outform DER -out $name.der 2>/dev/null
}
mkrsaca() {
    name=$1
    openssl genpkey -algorithm RSA -pkeyopt rsa_keygen_bits:2048 -out $name.key 2>/dev/null
    openssl req -new -x509 -key $name.key -out $name.pem -days 3650 -subj "/CN=$name" \
        -addext basicConstraints=critical,CA:TRUE -addext keyUsage=critical,keyCertSign,cRLSign 2>/dev/null
    openssl x509 -in $name.pem -outform DER -out $name.der 2>/dev/null
}
mkleaf() {
    name=$1; keyalg=$2; ca=$3; hash=$4
    printf 'subjectAltName=DNS:localhost,DNS:example.com\nkeyUsage=digitalSignature,keyEncipherment\nextendedKeyUsage=serverAuth\n' > $name.ext
    if [ "$keyalg" = EC256 ]; then
        openssl ecparam -name P-256 -genkey -noout -out $name.key 2>/dev/null
    elif [ "$keyalg" = EC384 ]; then
        openssl ecparam -name P-384 -genkey -noout -out $name.key 2>/dev/null
    else
        openssl genpkey -algorithm RSA -pkeyopt rsa_keygen_bits:2048 -out $name.key 2>/dev/null
    fi
    openssl req -new -key $name.key -out $name.csr -subj "/CN=localhost" 2>/dev/null
    openssl x509 -req -in $name.csr -CA $ca.pem -CAkey $ca.key -CAcreateserial -out $name.pem \
        -days 365 -sha$hash -extfile $name.ext 2>/dev/null
    openssl x509 -in $name.pem -outform DER -out $name.der 2>/dev/null
}
mkca ecca P-256
mkca ecca384 P-384
mkrsaca rsaca
mkleaf ecleaf EC256 ecca 256
mkleaf rsaleafbyec RSA ecca 256
mkleaf ecleafbyrsa EC256 rsaca 256
mkleaf ecleaf384 EC384 ecca384 384
mkleaf rsaleaf RSA rsaca 256
python3 - "$OUT" <<'PYEOF'
import os,sys
out=sys.argv[1]
names=["ecca","ecca384","rsaca","ecleaf","rsaleafbyec","ecleafbyrsa","ecleaf384","rsaleaf"]
lines=[]
for n in names:
    data=open(os.path.join(out,n+".der"),"rb").read()
    lines.append("static const unsigned char DER_%s[]={"%n.upper())
    for i in range(0,len(data),16):
        lines.append(",".join("0x%02x"%b for b in data[i:i+16])+",")
    lines.append("};")
    lines.append("static const unsigned int DERL_%s=%d;"%(n.upper(),len(data)))
open(os.path.join(out,"../B4-certs.h"),"w").write("\n".join(lines)+"\n")
bad=bytearray(open(os.path.join(out,"ecleaf.der"),"rb").read()); bad[-5]^=1
lines2=["static const unsigned char DER_ECLEAF_BADSIG[]={", ",".join("0x%02x"%b for b in bad), "};", "static const unsigned int DERL_ECLEAF_BADSIG=%d;"%len(bad)]
open(os.path.join(out,"../B4-certs-bad.h"),"w").write("\n".join(lines2)+"\n")
PYEOF
echo GENCERTS_OK
