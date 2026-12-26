#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
# HB-L3-kerberos-sec-gate.sh — Dual-arch (arm64 + amd64) gate for:
#   1. Host macOS baseline probe (Kerberos, GSS, SecKey ECDSA/RSA, SecureTransport TLS 1.2/1.3)
#   2. Static ABI, .tbd symbol parity & lipo -archs for Kerberos, GSS, Security on arm64 + amd64
#   3. Live arm64 HVF guest: probe + unmodified Homebrew curl --version + live HTTP/HTTPS
#   4. Live amd64 TCG guest: probe (with temporary fleet/x86-boot-allowed cleaned up on exit)
set -euo pipefail

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BUILD_ROOT=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
FLEET_X86_ALLOW="$ROOT/../fleet/x86-boot-allowed"
HOST_SDK=${HOST_SDK:-/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk}
BREW_PREFIX=${BREW_PREFIX:-/opt/homebrew}

ARCH_MODE="both"
while [ $# -gt 0 ]; do
    case "$1" in
        --arch)
            shift
            [ $# -gt 0 ] || { echo "usage: $0 [--arch arm64|amd64|both]" >&2; exit 2; }
            ARCH_MODE="$1"
            ;;
        --arch=*)
            ARCH_MODE="${1#--arch=}"
            ;;
        *)
            echo "usage: $0 [--arch arm64|amd64|both]" >&2
            exit 2
            ;;
    esac
    shift
done

case "$ARCH_MODE" in
    arm64|amd64|both) ;;
    *) echo "FAIL: unsupported --arch '$ARCH_MODE' (expected arm64|amd64|both)" >&2; exit 2 ;;
esac

WORK=$(mktemp -d /tmp/hb-l3-krb-sec-gate.XXXXXX)
SRV_PID=""
CREATED_X86_ALLOW=0
cleanup() {
    if [ -n "$SRV_PID" ]; then
        kill "$SRV_PID" 2>/dev/null || true
        wait "$SRV_PID" 2>/dev/null || true
    fi
    if [ "$CREATED_X86_ALLOW" -eq 1 ]; then
        rm -f "$FLEET_X86_ALLOW" 2>/dev/null || true
    fi
    rm -rf "$WORK"
}
trap cleanup EXIT

PROBE_SRC="$ROOT/tools/tests/HB-L3-kerberos-sec-gate.c"
FAILS=0
pass() { printf "  PASS  %s\n" "$1"; }
fail() { printf "  FAIL  %s\n" "$1"; FAILS=$((FAILS + 1)); }

# --- Generate ephemeral test certificates in $WORK/certs ---
CERTS="$WORK/certs"
mkdir -p "$CERTS/newcerts"
: > "$CERTS/index.txt"
echo "1000" > "$CERTS/serial"
openssl req -x509 -newkey rsa:2048 -sha256 -nodes -keyout "$CERTS/ca.key" -out "$CERTS/ca.pem" \
    -days 3650 -subj "/CN=Eden HB-L3 Test CA" \
    -addext "basicConstraints=critical,CA:TRUE" \
    -addext "keyUsage=critical,keyCertSign,cRLSign" \
    -addext "subjectKeyIdentifier=hash" 2>/dev/null
cat > "$CERTS/ca.cnf" <<EOF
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
subjectKeyIdentifier = hash
authorityKeyIdentifier = keyid:always,issuer
subjectAltName = DNS:localhost,IP:127.0.0.1,IP:10.0.2.2
EOF
openssl req -newkey rsa:2048 -sha256 -nodes -keyout "$CERTS/valid.key" -out "$CERTS/valid.csr" -subj "/CN=localhost" 2>/dev/null
openssl ca -batch -config "$CERTS/ca.cnf" -extensions ext_valid -days 365 -in "$CERTS/valid.csr" -out "$CERTS/valid.pem" 2>/dev/null
openssl req -x509 -newkey rsa:2048 -sha256 -nodes -keyout "$CERTS/untrusted.key" -out "$CERTS/untrusted.pem" \
    -days 365 -subj "/CN=localhost" \
    -addext "basicConstraints=critical,CA:FALSE" -addext "subjectAltName=DNS:localhost,IP:127.0.0.1,IP:10.0.2.2" 2>/dev/null
openssl x509 -in "$CERTS/ca.pem" -outform DER -out "$CERTS/ca.der"

# Ephemeral host-only SecKey test keys (used ONLY when host macOS Seatbelt blocks CDSA keygen)
/usr/bin/openssl genrsa 2048 2>/dev/null | /usr/bin/openssl rsa -outform DER -out "$CERTS/rsa2048.der" 2>/dev/null
python3 - "$CERTS" <<'PY'
import re, subprocess, sys
certs = sys.argv[1]
for curve, outname, nbytes in [("prime256v1", "ec_p256.bin", 32), ("secp384r1", "ec_p384.bin", 48)]:
    pem = subprocess.check_output(["openssl", "ecparam", "-name", curve, "-genkey", "-noout"], stderr=subprocess.DEVNULL, text=True)
    txt = subprocess.check_output(["openssl", "ec", "-text", "-noout"], input=pem, stderr=subprocess.DEVNULL, text=True)
    m_priv = re.search(r"priv:\s*\n((?:\s+[0-9a-fA-F:]+\n)+)", txt)
    m_pub = re.search(r"pub:\s*\n((?:\s+[0-9a-fA-F:]+\n)+)", txt)
    priv = bytes(int(x, 16) for x in re.findall(r"[0-9a-fA-F]{2}", m_priv.group(1)))
    pub = bytes(int(x, 16) for x in re.findall(r"[0-9a-fA-F]{2}", m_pub.group(1)))
    priv = priv[-nbytes:].rjust(nbytes, b"\x00")
    assert pub[0] == 0x04 and len(pub) == 1 + 2 * nbytes
    with open(f"{certs}/{outname}", "wb") as f:
        f.write(pub + priv)
PY

# --- Start local multi-port HTTP + TLS 1.2 + TLS 1.3 + untrusted TLS test server ---
PORTS_FILE="$WORK/ports.env"
python3 - "$CERTS" "$PORTS_FILE" > "$WORK/server.log" 2>&1 <<'PY' &
import os, socket, ssl, sys, threading

certs, ports_file = sys.argv[1:3]

def serve_loop(sock, ssl_ctx, body):
    resp = (
        f"HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\n"
        f"Content-Length: {len(body)}\r\nConnection: close\r\n\r\n{body}"
    ).encode()
    while True:
        try:
            conn, _ = sock.accept()
        except OSError:
            break
        def handle(c=conn):
            c.settimeout(5.0)
            try:
                if ssl_ctx:
                    c = ssl_ctx.wrap_socket(c, server_side=True)
                try:
                    c.recv(4096)
                except Exception:
                    pass
                c.sendall(resp)
            except Exception:
                pass
            finally:
                try: c.close()
                except Exception: pass
        threading.Thread(target=handle, daemon=True).start()

def make_sock():
    s = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    s.bind(("0.0.0.0", 0))
    s.listen(32)
    return s, s.getsockname()[1]

s_http, p_http = make_sock()
s_12, p_12 = make_sock()
s_13, p_13 = make_sock()
s_un, p_un = make_sock()

ctx12 = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
ctx12.minimum_version = ssl.TLSVersion.TLSv1_2
ctx12.maximum_version = ssl.TLSVersion.TLSv1_2
ctx12.load_cert_chain(f"{certs}/valid.pem", f"{certs}/valid.key")

ctx13 = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
ctx13.minimum_version = ssl.TLSVersion.TLSv1_3
ctx13.maximum_version = ssl.TLSVersion.TLSv1_3
ctx13.load_cert_chain(f"{certs}/valid.pem", f"{certs}/valid.key")

ctxun = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
ctxun.minimum_version = ssl.TLSVersion.TLSv1_2
ctxun.load_cert_chain(f"{certs}/untrusted.pem", f"{certs}/untrusted.key")

for args in [
    (s_http, None, "EDEN_HTTP_OK\n"),
    (s_12, ctx12, "EDEN_TLS_OK\n"),
    (s_13, ctx13, "EDEN_TLS_OK\n"),
    (s_un, ctxun, "EDEN_TLS_UNTRUSTED\n"),
]:
    threading.Thread(target=serve_loop, args=args, daemon=True).start()

with open(ports_file + ".tmp", "w") as f:
    f.write(f"PORT_HTTP={p_http}\nPORT12={p_12}\nPORT13={p_13}\nPORT_UNTRUSTED={p_un}\n")
os.replace(ports_file + ".tmp", ports_file)

threading.Event().wait()
PY
SRV_PID=$!

for _ in $(seq 1 50); do
    [ -f "$PORTS_FILE" ] && break
    sleep 0.1
done
[ -f "$PORTS_FILE" ] || { echo "FAIL: local TLS/HTTP server failed to start"; cat "$WORK/server.log"; exit 1; }
# shellcheck disable=SC1090
. "$PORTS_FILE"
echo "Local test server listening: HTTP=$PORT_HTTP TLS1.2=$PORT12 TLS1.3=$PORT13 UNTRUSTED=$PORT_UNTRUSTED"

echo "=== [1/4] Host macOS baseline probe ==="
HOST_BIN="$WORK/probe-host"
clang -mmacosx-version-min=15.0 -Wno-deprecated-declarations \
    -isysroot "$HOST_SDK" \
    -framework CoreFoundation -framework Kerberos -framework Security \
    "$PROBE_SRC" -o "$HOST_BIN"

HOST_OUT=$("$HOST_BIN" --host --key-dir "$CERTS" --tls-host 127.0.0.1 --port12 "$PORT12" --port13 "$PORT13" --port-untrusted "$PORT_UNTRUSTED" --ca-der "$CERTS/ca.der" || true)
echo "$HOST_OUT" | sed 's/^/  [host] /'
if echo "$HOST_OUT" | grep -q "^HB_L3_KERBEROS_SEC_PROBE_DONE fails=0$"; then
    pass "Host macOS baseline probe (Kerberos + GSS + SecKey ECDSA/RSA + SecureTransport)"
else
    fail "Host macOS baseline probe failed"
    exit 1
fi
# Verify host TLS 1.2 + TLS 1.3 valid accept and wrong-host/untrusted reject against the local server
python3 - "$CERTS/ca.pem" "$PORT12" "$PORT13" "$PORT_UNTRUSTED" <<'PY'
import socket, ssl, sys
ca, p12, p13, pun = sys.argv[1], int(sys.argv[2]), int(sys.argv[3]), int(sys.argv[4])
def probe(port, host, use_ca, min_v, max_v):
    ctx = ssl.create_default_context(cafile=ca if use_ca else None)
    ctx.minimum_version = min_v
    ctx.maximum_version = max_v
    with socket.create_connection(("127.0.0.1", port), timeout=5) as s:
        with ctx.wrap_socket(s, server_hostname=host) as ss:
            ss.sendall(b"GET / HTTP/1.1\r\nHost: localhost\r\nConnection: close\r\n\r\n")
            return ss.recv(512).decode("utf-8", "replace")
assert "EDEN_TLS_OK" in probe(p12, "localhost", True, ssl.TLSVersion.TLSv1_2, ssl.TLSVersion.TLSv1_2)
assert "EDEN_TLS_OK" in probe(p13, "localhost", True, ssl.TLSVersion.TLSv1_3, ssl.TLSVersion.TLSv1_3)
for port, host, use_ca in [(p12, "wrong.eden.test", True), (pun, "localhost", False)]:
    try:
        probe(port, host, use_ca, ssl.TLSVersion.TLSv1_2, ssl.TLSVersion.TLSv1_3)
        raise SystemExit(f"expected TLS reject for {host}:{port}")
    except ssl.SSLError:
        pass
print("  [host-tls] TLS 1.2 valid=PASS TLS 1.3 valid=PASS wrong_host=REJECT untrusted=REJECT")
PY
pass "Host local TLS 1.2/1.3 server baseline (valid accept + wrong-host/untrusted reject)"

verify_static_arch() {
    local arch="$1"
    local expect_lipo="$arch"
    [ "$arch" = "amd64" ] && expect_lipo="x86_64"
    local sysroot="$BUILD_ROOT/sysroot-$arch"
    echo "=== [2/4] Static ABI, TBD symbol parity & lipo ($arch: $sysroot) ==="

    python3 - "$arch" "$expect_lipo" "$sysroot" "$HOST_SDK" <<'PY'
import os, re, subprocess, sys

arch, expect_lipo, sysroot, sdk = sys.argv[1:5]
fails = 0

def ok(msg): print(f"  PASS  [{arch}] {msg}")
def bad(msg):
    global fails
    print(f"  FAIL  [{arch}] {msg}")
    fails += 1

def nm_exports(path):
    out = subprocess.check_output(["nm", "-gU", path], text=True)
    return set(ln.split()[-1] for ln in out.splitlines() if ln.strip())

def parse_tbd_syms(path):
    txt = open(path).read()
    syms = set()
    in_syms = False
    buf = ""
    for line in txt.splitlines():
        s = line.strip()
        if s.startswith("symbols:"):
            in_syms = True
            buf = s[len("symbols:"):]
            if "]" in buf:
                in_syms = False
                for m in re.findall(r"_[A-Za-z0-9_$]+", buf): syms.add(m)
                buf = ""
        elif in_syms:
            buf += " " + s
            if "]" in s:
                in_syms = False
                for m in re.findall(r"_[A-Za-z0-9_$]+", buf): syms.add(m)
                buf = ""
    return syms

def check_fw(name, install_line, tbd_rel, req_syms=None):
    bin_path = os.path.join(sysroot, f"System/Library/Frameworks/{name}.framework/Versions/A/{name}")
    if not os.path.isfile(bin_path):
        bad(f"missing {bin_path}")
        return
    la = subprocess.check_output(["lipo", "-archs", bin_path], text=True).strip()
    if la == expect_lipo:
        ok(f"{name}.framework lipo -archs == {la}")
    else:
        bad(f"{name}.framework lipo -archs == {la} (expected {expect_lipo})")
    ot = subprocess.check_output(["otool", "-L", bin_path], text=True)
    if install_line in ot:
        ok(f"{name}.framework install_name + versions match")
    else:
        bad(f"{name}.framework wrong install_name/versions: {ot.splitlines()[1:2]}")
    if "/opt/homebrew" in ot or "/usr/local" in ot:
        bad(f"{name}.framework has forbidden host dylib reference in otool -L")
    else:
        ok(f"{name}.framework zero /opt/homebrew or /usr/local dylib refs")
    got = nm_exports(bin_path)
    if tbd_rel:
        tbd = parse_tbd_syms(os.path.join(sdk, tbd_rel))
        miss = sorted(tbd - got)
        if not miss:
            ok(f"{name}.framework exports {len(tbd)}/{len(tbd)} host {name}.tbd symbols")
        else:
            bad(f"{name}.framework missing {len(miss)}/{len(tbd)} symbols: {miss[:10]}")
    if req_syms:
        miss = sorted(set(req_syms) - got)
        if not miss:
            ok(f"{name}.framework exports all {len(req_syms)} required SecKey/SecureTransport symbols")
        else:
            bad(f"{name}.framework missing required symbols: {miss}")

check_fw(
    "Kerberos",
    "/System/Library/Frameworks/Kerberos.framework/Versions/A/Kerberos (compatibility version 5.0.0, current version 6.0.0)",
    "System/Library/Frameworks/Kerberos.framework/Kerberos.tbd",
)
check_fw(
    "GSS",
    "/System/Library/Frameworks/GSS.framework/Versions/A/GSS (compatibility version 1.0.0, current version 1.0.0)",
    "System/Library/Frameworks/GSS.framework/GSS.tbd",
)
check_fw(
    "LDAP",
    "/System/Library/Frameworks/LDAP.framework/Versions/A/LDAP (compatibility version 1.0.0, current version 2.4.0)",
    "System/Library/Frameworks/LDAP.framework/LDAP.tbd",
)
check_fw(
    "Security",
    "/System/Library/Frameworks/Security.framework/Versions/A/Security (compatibility version 1.0.0, current version 61901.80.25)",
    None,
    req_syms=[
        "_SecKeyCreateRandomKey", "_SecKeyCopyPublicKey",
        "_SecKeyCopyExternalRepresentation", "_SecKeyCreateWithData",
        "_SecKeyCreateSignature", "_SecKeyVerifySignature",
        "_SSLCreateContext", "_SSLSetIOFuncs", "_SSLSetConnection",
        "_SSLSetPeerDomainName", "_SSLHandshake", "_SSLRead",
        "_SSLWrite", "_SSLClose", "_SSLCopyPeerTrust",
        "_SecTrustEvaluateWithError",
    ],
)

sys.exit(0 if fails == 0 else 1)
PY
    if [ $? -ne 0 ]; then
        FAILS=$((FAILS + 1))
    fi
}

build_guest_probe() {
    local arch="$1"
    local clang_arch="$arch"
    local min_ver="11.0"
    if [ "$arch" = "amd64" ]; then
        clang_arch="x86_64"
        min_ver="10.15"
    fi
    local sysroot="$BUILD_ROOT/sysroot-$arch"
    local out_bin="$WORK/probe-$arch"

    clang -arch "$clang_arch" -mmacosx-version-min="$min_ver" -Wno-deprecated-declarations \
        -isysroot "$HOST_SDK" \
        -Wl,-syslibroot,"$sysroot" \
        -F"$sysroot/System/Library/Frameworks" \
        -L"$sysroot/usr/lib" \
        -framework CoreFoundation -framework Kerberos -framework Security -lSystem \
        "$PROBE_SRC" -o "$out_bin"
    echo "$out_bin"
}

run_qemu_serial_gate() {
    local arch="$1" serial="$2" qerr="$3" cmds="$4" timeout_s="$5" done_marker="$6"
    shift 6
    python3 - "$serial" "$qerr" "$cmds" "$timeout_s" "$done_marker" "$@" <<'PY'
import os, re, select, subprocess, sys, time

serial_path, qerr_path, cmd_path, timeout_s, done_marker = sys.argv[1:6]
argv = sys.argv[6:]
timeout = float(timeout_s)

cmds = [ln.rstrip("\r\n") for ln in open(cmd_path, encoding="utf-8") if ln.strip()]
logf = open(serial_path, "wb", buffering=0)
errf = open(qerr_path, "wb", buffering=0)
proc = subprocess.Popen(argv, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=errf, bufsize=0)

def clean(b):
    s = b.decode("utf-8", "replace").replace("\r", "")
    return re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", s)

buf = bytearray()
sent_login = False
cmd_idx = 0
last_send = 0.0
t0 = time.time()
rc = 1
reason = "timeout"

try:
    fd = proc.stdout.fileno()
    while time.time() - t0 < timeout:
        if proc.poll() is not None:
            reason = f"qemu exited ({proc.returncode})"
            break
        r, _, _ = select.select([fd], [], [], 0.5)
        if r:
            chunk = os.read(fd, 4096)
            if chunk:
                logf.write(chunk)
                buf.extend(chunk)
        txt = clean(buf)
        if "panic(" in txt or "Kernel panic" in txt or "Debugger called:" in txt:
            time.sleep(2.0)
            reason = "kernel panic detected"
            break
        if re.search(rf"^{re.escape(done_marker)}$", txt, re.M):
            rc = 0
            reason = "gate commands completed"
            break
        if not sent_login and "login:" in txt:
            sent_login = True
            proc.stdin.write((cmds[0] + "\n").encode())
            proc.stdin.flush()
            cmd_idx = 1
            last_send = time.time()
        elif sent_login and cmd_idx < len(cmds):
            prev = cmds[cmd_idx - 1]
            if "HB-L3-kerberos-sec-probe" in prev and "HB_L3_KERBEROS_SEC_PROBE_DONE" not in txt:
                if (time.time() - last_send) < 90.0:
                    continue
            gap = 4.0
            tail = txt[-120:]
            if (time.time() - last_send) >= gap and (re.search(r"[#$]\s*$", tail) or (time.time() - last_send) >= 15.0):
                proc.stdin.write((cmds[cmd_idx] + "\n").encode())
                proc.stdin.flush()
                cmd_idx += 1
                last_send = time.time()
finally:
    try:
        proc.terminate()
        proc.wait(timeout=3)
    except Exception:
        try:
            proc.kill()
            proc.wait(timeout=2)
        except Exception:
            pass
    logf.close()
    errf.close()

print(f"  QEMU_RUN rc={rc} elapsed={time.time()-t0:.1f}s reason={reason}")
sys.exit(rc)
PY
}

check_probe_log() {
    local arch="$1" clean_log="$2"
    if grep -Eq "panic\(|Kernel panic|Debugger called:" "$clean_log"; then
        fail "[$arch] Kernel panic detected"
    else
        pass "[$arch] Zero kernel panics"
    fi
    if grep -q "^REPORTCRASH_CORPSES=0$" "$clean_log"; then
        pass "[$arch] Zero ReportCrash corpses"
    else
        fail "[$arch] ReportCrash corpses detected or unchecked"
    fi
    for tok in \
        KRB_OIDS KRB_INDICATE_MECHS KRB_NAME_IMPORT_DISPLAY KRB_NAME_DUP_CMP \
        KRB_NAME_EXPORT_RT KRB_DISPLAY_STATUS KRB_INIT_SEC_CTX_NO_TICKET KRB5_PRINC_ROUNDTRIP \
        GSS_OIDS_CFSTR GSS_APPLE_HELPERS LDAP_OPENLDAP_BER_URL \
        SECKEY_ECDSA_P256 SECKEY_ECDSA_P384 SECKEY_RSA2048_PKCS1 SECKEY_RSA2048_PSS \
        TLS12_VALID_ACCEPT TLS13_VALID_ACCEPT TLS_WRONG_HOST_REJECT TLS_UNTRUSTED_CERT_REJECT; do
        if grep -q "^PROBE_PASS $tok " "$clean_log"; then
            pass "[$arch] $tok"
        else
            fail "[$arch] $tok"
        fi
    done
    if grep -q "^HB_L3_KERBEROS_SEC_PROBE_DONE fails=0$" "$clean_log"; then
        pass "[$arch] guest probe overall fails=0"
    else
        fail "[$arch] guest probe overall fails != 0"
    fi
}

run_guest_arm64() {
    echo "=== [3/4] Live arm64 guest verification (qemu-system-aarch64 HVF + Homebrew curl) ==="
    local sysroot="$BUILD_ROOT/sysroot-arm64"
    local base="$BUILD_ROOT/sysroot-arm64-good"
    [ -d "$base" ] || base="$sysroot"
    local probe_bin
    probe_bin=$(build_guest_probe arm64)

    local clone="$WORK/sysroot-arm64-clone"
    cp -cR "$base" "$clone" 2>/dev/null || cp -R "$base" "$clone"

    for fw in Kerberos GSS Security LDAP SystemConfiguration; do
        if [ -d "$sysroot/System/Library/Frameworks/$fw.framework" ]; then
            rm -rf "$clone/System/Library/Frameworks/$fw.framework"
            cp -R "$sysroot/System/Library/Frameworks/$fw.framework" "$clone/System/Library/Frameworks/$fw.framework"
        fi
    done
    if [ -f "$sysroot/usr/lib/liblzma.5.dylib" ]; then
        cp -f "$sysroot/usr/lib/liblzma.5.dylib" "$clone/usr/lib/liblzma.5.dylib"
        ln -sfn liblzma.5.dylib "$clone/usr/lib/liblzma.dylib"
    fi
    for l in libsystem_oslog libsystem_sysctl libsystem_telemetry libsystem_trust libsystem_util libsystem_voucher; do
        [ -f "$sysroot/usr/lib/system/$l.dylib" ] && cp -f "$sysroot/usr/lib/system/$l.dylib" "$clone/usr/lib/system/$l.dylib"
    done
    mkdir -p "$clone/usr/local/bin" "$clone/usr/local/share/hb-l3"
    cp -f "$probe_bin" "$clone/usr/local/bin/HB-L3-kerberos-sec-probe"
    chmod 755 "$clone/usr/local/bin/HB-L3-kerberos-sec-probe"
    cp -f "$CERTS/ca.der" "$CERTS/ca.pem" "$clone/usr/local/share/hb-l3/"

    if [ -x "$BREW_PREFIX/opt/curl/bin/curl" ]; then
        local closure_list="$WORK/curl-closure.txt"
        python3 "$ROOT/tools/tests/corpus-cli-100/hb-closure.py" "$BREW_PREFIX/opt/curl/bin/curl" > "$closure_list"
        while IFS= read -r p; do
            [ -n "$p" ] && [ -f "$p" ] || continue
            mkdir -p "$clone$(dirname "$p")"
            cp -fL "$p" "$clone$p"
            chmod 755 "$clone$p"
        done < "$closure_list"
    fi

    local img_base="$WORK/eden-arm64"
    export EDEN_HFS="${EDEN_HFS:-native}"
    export EDEN_PE="${EDEN_PE:-python}" EDEN_FAT="${EDEN_FAT:-python}" EDEN_ELF="${EDEN_ELF:-python}"
    export EDEN_DISK="${EDEN_DISK:-python}" EDEN_VERIFY="${EDEN_VERIFY:-python}"
    export EDEN_KCGEN="${EDEN_KCGEN:-python}" EDEN_STAMP="${EDEN_STAMP:-python}"

    echo "  [arm64] Building temp arm64 image..."
    ( cd "$ROOT" && sh tools/mkimage.sh --arch arm64 --format real --root "$clone" --boot-args "serial=3" -o "${img_base}.img" ) > "$WORK/mkimage-arm64.log" 2>&1 || {
        fail "[arm64] mkimage.sh failed"
        tail -20 "$WORK/mkimage-arm64.log"
        return 1
    }

    local qemu="${QEMU_AARCH64:-/opt/homebrew/bin/qemu-system-aarch64}"
    local fw="${LADDER_FW:-/opt/homebrew/share/qemu/edk2-aarch64-code.fd}"
    local esp="${img_base}.esp.img"
    local hfs="${img_base}.hfs.img"
    local serial="$WORK/arm64-serial.log"
    local qerr="$WORK/arm64-qemu.stderr"
    local cmds="$WORK/arm64-cmds.txt"
    local s_http="http"
    local s_https="https"

    cat > "$cmds" <<EOF
root
uname -a
ifconfig en0 10.0.2.15 netmask 255.255.255.0 up 2>/dev/null || true
route add default 10.0.2.2 2>/dev/null || true
/usr/local/bin/HB-L3-kerberos-sec-probe --tls-host 10.0.2.2 --port12 $PORT12 --port13 $PORT13 --port-untrusted $PORT_UNTRUSTED --ca-der /usr/local/share/hb-l3/ca.der
/opt/homebrew/opt/curl/bin/curl --version 2>&1 && echo "CURL_VERSION_RC=0"
/opt/homebrew/opt/curl/bin/curl -fsS "${s_http}://10.0.2.2:${PORT_HTTP}/" 2>&1 && echo "CURL_HTTP_RC=0"
/opt/homebrew/opt/curl/bin/curl -fsS --cacert /usr/local/share/hb-l3/ca.pem --resolve localhost:${PORT13}:10.0.2.2 "${s_https}://localhost:${PORT13}/" 2>&1 && echo "CURL_HTTPS_RC=0"
echo "REPORTCRASH_CORPSES=\$(ls /Library/Logs/DiagnosticReports/*.crash 2>/dev/null | wc -l | tr -d ' ')"
echo "HB_L3_ARM64_GATE_DONE"
EOF

    run_qemu_serial_gate arm64 "$serial" "$qerr" "$cmds" "${ARM64_GATE_TIMEOUT:-240}" "HB_L3_ARM64_GATE_DONE" \
        "$qemu" -M virt,gic-version=3,highmem=on -accel hvf -cpu host -m 2G -smp 1 \
        -bios "$fw" \
        -drive "if=none,id=esp,format=raw,file=$esp" \
        -device virtio-blk-device,drive=esp \
        -device virtio-rng-device \
        -netdev user,id=net0 -device virtio-net-pci,netdev=net0 \
        -display none -monitor none -no-reboot -no-shutdown \
        -device ahci,id=ahci0 \
        -drive "if=none,id=root,format=raw,file=$hfs" \
        -device ide-hd,drive=root,bus=ahci0.0 \
        -snapshot -serial stdio || true

    local clean_log="$WORK/arm64-clean.log"
    python3 - "$serial" "$clean_log" <<'PY'
import re, sys
raw = open(sys.argv[1], "rb").read().decode("utf-8", "replace").replace("\r", "")
raw = re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", raw)
open(sys.argv[2], "w", encoding="utf-8").write(raw)
PY

    grep -E "^(PROBE_|HB_L3_|Darwin |curl |CURL_|EDEN_|dyld:|Library not loaded:|  Reason:|  tried:)" "$clean_log" | head -n 60 | sed 's/^/  [arm64-guest] /' || true

    check_probe_log arm64 "$clean_log"
    if grep -q "^CURL_VERSION_RC=0$" "$clean_log" && grep -q "^curl " "$clean_log" && ! grep -q "Library not loaded:" "$clean_log"; then
        pass "[arm64] unmodified Homebrew curl --version cleanly loaded via dyld (0 missing libs/syms)"
    else
        fail "[arm64] unmodified Homebrew curl --version failed or had dyld errors"
    fi
    if grep -q "^EDEN_HTTP_OK$" "$clean_log" && grep -q "^CURL_HTTP_RC=0$" "$clean_log"; then
        pass "[arm64] unmodified Homebrew curl live HTTP request"
    else
        fail "[arm64] unmodified Homebrew curl live HTTP request"
    fi
    if grep -q "^EDEN_TLS_OK$" "$clean_log" && grep -q "^CURL_HTTPS_RC=0$" "$clean_log"; then
        pass "[arm64] unmodified Homebrew curl live HTTPS request"
    else
        fail "[arm64] unmodified Homebrew curl live HTTPS request"
    fi
}

run_guest_amd64() {
    echo "=== [4/4] Live amd64 guest verification (qemu-system-x86_64 TCG) ==="
    if [ ! -f "$FLEET_X86_ALLOW" ]; then
        mkdir -p "$(dirname "$FLEET_X86_ALLOW")"
        touch "$FLEET_X86_ALLOW"
        CREATED_X86_ALLOW=1
    fi

    local sysroot="$BUILD_ROOT/sysroot-amd64"
    local probe_bin
    probe_bin=$(build_guest_probe amd64)

    local clone="$WORK/sysroot-amd64-clone"
    cp -cR "$sysroot" "$clone" 2>/dev/null || cp -R "$sysroot" "$clone"
    rm -rf "$clone/System/Library/Extensions/IO80211Family.kext"
    mkdir -p "$clone/usr/local/bin" "$clone/usr/local/share/hb-l3"
    cp -f "$probe_bin" "$clone/usr/local/bin/HB-L3-kerberos-sec-probe"
    chmod 755 "$clone/usr/local/bin/HB-L3-kerberos-sec-probe"
    cp -f "$CERTS/ca.der" "$CERTS/ca.pem" "$clone/usr/local/share/hb-l3/"

    local img_base="$WORK/eden-amd64"
    export EDEN_HFS="${EDEN_HFS:-native}"
    export EDEN_PE="${EDEN_PE:-python}" EDEN_FAT="${EDEN_FAT:-python}" EDEN_ELF="${EDEN_ELF:-python}"
    export EDEN_DISK="${EDEN_DISK:-python}" EDEN_VERIFY="${EDEN_VERIFY:-python}"
    export EDEN_KCGEN="${EDEN_KCGEN:-python}" EDEN_STAMP="${EDEN_STAMP:-python}"

    echo "  [amd64] Building temp x86_64 image from sysroot-amd64..."
    ( cd "$ROOT" && sh tools/mkimage.sh --arch x86_64 --format real --root "$clone" -o "${img_base}.img" ) > "$WORK/mkimage-amd64.log" 2>&1 || {
        fail "[amd64] mkimage.sh failed"
        tail -20 "$WORK/mkimage-amd64.log"
        return 1
    }

    local qemu="${QEMU:-/opt/homebrew/bin/qemu-system-x86_64}"
    local fw="${OVMF_CODE:-/opt/homebrew/share/qemu/edk2-x86_64-code.fd}"
    local esp="${img_base}.esp.img"
    local hfs="${img_base}.hfs.img"
    local serial="$WORK/amd64-serial.log"
    local qerr="$WORK/amd64-qemu.stderr"
    local cmds="$WORK/amd64-cmds.txt"

    cat > "$cmds" <<EOF
root
uname -a
i=0; while [ \$i -lt 30 ]; do /usr/sbin/ifconfig en0 2>/dev/null | grep -q "inet 10\\.0\\.2\\.15" && break; sleep 1; i=\$((i+1)); done
/usr/sbin/ifconfig en0 2>&1 || true
/usr/local/bin/HB-L3-kerberos-sec-probe --tls-host 10.0.2.2 --port12 $PORT12 --port13 $PORT13 --port-untrusted $PORT_UNTRUSTED --ca-der /usr/local/share/hb-l3/ca.der || /bin/sh -c 'sleep 2; head -n 60 /Library/Logs/DiagnosticReports/HB-L3-*.crash 2>/dev/null || ls -la /Library/Logs/DiagnosticReports/'
echo "REPORTCRASH_CORPSES=\$(ls /Library/Logs/DiagnosticReports/*.crash 2>/dev/null | wc -l | tr -d ' ')"
echo "HB_L3_AMD64_GATE_DONE"
EOF

    run_qemu_serial_gate amd64 "$serial" "$qerr" "$cmds" "${AMD64_GATE_TIMEOUT:-540}" "HB_L3_AMD64_GATE_DONE" \
        "$qemu" -M q35 -cpu Penryn -m 2G -accel tcg \
        -device virtio-rng-pci \
        -netdev user,id=net0 -device virtio-net-pci,netdev=net0 \
        -drive "file=$esp,format=raw,file.locking=off" \
        -drive "file=$hfs,format=raw,file.locking=off" \
        -drive "if=pflash,format=raw,readonly=on,file=$fw" \
        -snapshot -display none -monitor none \
        -no-reboot -no-shutdown -serial stdio || true

    local clean_log="$WORK/amd64-clean.log"
    python3 - "$serial" "$clean_log" <<'PY'
import re, sys
raw = open(sys.argv[1], "rb").read().decode("utf-8", "replace").replace("\r", "")
raw = re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", raw)
open(sys.argv[2], "w", encoding="utf-8").write(raw)
PY

    grep -E "^(PROBE_|HB_L3_|Darwin |dyld:|Library not loaded:|  Reason:|  tried:)|Segmentation|segmentation fault|Bus error|Abort|Illegal|Killed|Trace/BPT|Error|ReportCrash:" "$clean_log" | head -n 80 | sed 's/^/  [amd64-guest] /' || true
    if ! grep -q "^HB_L3_KERBEROS_SEC_PROBE_DONE fails=0$" "$clean_log"; then
        echo "  [amd64-guest-crash] --- crash report excerpt ---"
        grep -A 60 "Process:" "$clean_log" | head -n 65 | sed 's/^/  [amd64-guest-crash] /' || true
    fi
    check_probe_log amd64 "$clean_log"
}

if [ "$ARCH_MODE" = "arm64" ] || [ "$ARCH_MODE" = "both" ]; then
    verify_static_arch arm64
fi
if [ "$ARCH_MODE" = "amd64" ] || [ "$ARCH_MODE" = "both" ]; then
    verify_static_arch amd64
fi
if [ "$ARCH_MODE" = "arm64" ] || [ "$ARCH_MODE" = "both" ]; then
    run_guest_arm64
fi
if [ "$ARCH_MODE" = "amd64" ] || [ "$ARCH_MODE" = "both" ]; then
    run_guest_amd64
fi

echo "=== HB-L3-kerberos-sec-gate SUMMARY: FAILS=$FAILS (arch=$ARCH_MODE) ==="
[ "$FAILS" -eq 0 ]
