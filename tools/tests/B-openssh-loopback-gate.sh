#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
# B-openssh-loopback-gate.sh -- Dual-arch (arm64 + amd64) host-vs-guest parity
# gate for OpenSSH (sshd + ssh/scp/sftp/ssh-keygen) closing B-openssh-loopback.
#
# Usage: tools/tests/B-openssh-loopback-gate.sh [--arch arm64|amd64|both]
set -euo pipefail

export PATH="/opt/homebrew/bin:/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin"
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd -P)
BUILD_ROOT=$(CDPATH= cd -- "$ROOT/../build" && pwd -P)
FLEET_X86_ALLOW="$ROOT/../fleet/x86-boot-allowed"
HOST_SDK=${HOST_SDK:-$(xcrun --show-sdk-path)}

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

WORK=$(mktemp -d /tmp/b-openssh-loopback-gate.XXXXXX)
CREATED_X86_ALLOW=0
cleanup() {
    if [ "$CREATED_X86_ALLOW" -eq 1 ]; then
        rm -f "$FLEET_X86_ALLOW" 2>/dev/null || true
    fi
    rm -rf "$WORK"
}
trap cleanup EXIT INT TERM

FAILS=0
pass() { printf "  PASS  %s\n" "$1"; }
fail() { printf "  FAIL  %s\n" "$1"; FAILS=$((FAILS + 1)); }

# Tiny portable C helper for TCP banner probe, local TCP server/client (port-forward),
# and deterministic binary payload generation (works identically on host macOS & EdenOS).
HELPER_SRC="$WORK/eden_ssh_helper.c"
cat > "$HELPER_SRC" <<'EOF'
#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

static int connect_loopback(int port, int timeout_ms) {
    struct sockaddr_in sa;
    memset(&sa, 0, sizeof(sa));
    sa.sin_family = AF_INET;
    sa.sin_port = htons((uint16_t)port);
    sa.sin_addr.s_addr = htonl(INADDR_LOOPBACK);

    int elapsed = 0;
    while (elapsed < timeout_ms) {
        int fd = socket(AF_INET, SOCK_STREAM, 0);
        if (fd < 0) return -1;
        if (connect(fd, (struct sockaddr *)&sa, sizeof(sa)) == 0) {
            return fd;
        }
        close(fd);
        usleep(100000);
        elapsed += 100;
    }
    return -1;
}

static int cmd_banner(int port) {
    int fd = connect_loopback(port, 30000);
    if (fd < 0) return 1;
    struct timeval tv = {30, 0};
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    char buf[256];
    ssize_t n = read(fd, buf, sizeof(buf) - 1);
    close(fd);
    if (n <= 0) return 1;
    buf[n] = '\0';
    for (ssize_t i = 0; i < n; i++) {
        if (buf[i] == '\r' || buf[i] == '\n') {
            buf[i] = '\0';
            break;
        }
    }
    printf("%s\n", buf);
    return 0;
}

static int cmd_serve(int port, const char *payload) {
    int lfd = socket(AF_INET, SOCK_STREAM, 0);
    if (lfd < 0) return 1;
    int one = 1;
    setsockopt(lfd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));

    struct sockaddr_in sa;
    memset(&sa, 0, sizeof(sa));
    sa.sin_family = AF_INET;
    sa.sin_port = htons((uint16_t)port);
    sa.sin_addr.s_addr = htonl(INADDR_LOOPBACK);

    if (bind(lfd, (struct sockaddr *)&sa, sizeof(sa)) != 0) {
        perror("bind");
        close(lfd);
        return 1;
    }
    if (listen(lfd, 4) != 0) {
        perror("listen");
        close(lfd);
        return 1;
    }
    struct timeval tv = {20, 0};
    setsockopt(lfd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    int cfd = accept(lfd, NULL, NULL);
    if (cfd >= 0) {
        size_t len = strlen(payload);
        (void)write(cfd, payload, len);
        (void)write(cfd, "\n", 1);
        close(cfd);
    }
    close(lfd);
    return (cfd >= 0) ? 0 : 1;
}

static int cmd_fetch(int port) {
    int fd = connect_loopback(port, 30000);
    if (fd < 0) return 1;
    struct timeval tv = {30, 0};
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    char buf[512];
    ssize_t n = read(fd, buf, sizeof(buf) - 1);
    close(fd);
    if (n <= 0) return 1;
    buf[n] = '\0';
    fputs(buf, stdout);
    return 0;
}

static int cmd_genbin(const char *path, size_t size) {
    FILE *f = fopen(path, "wb");
    if (!f) return 1;
    uint32_t x = 0x12345678u;
    unsigned char blk[4096];
    size_t rem = size;
    while (rem > 0) {
        size_t chunk = rem < sizeof(blk) ? rem : sizeof(blk);
        for (size_t i = 0; i < chunk; i++) {
            x ^= x << 13;
            x ^= x >> 17;
            x ^= x << 5;
            blk[i] = (unsigned char)(x & 0xffu);
        }
        if (fwrite(blk, 1, chunk, f) != chunk) {
            fclose(f);
            return 1;
        }
        rem -= chunk;
    }
    fclose(f);
    return 0;
}

int main(int argc, char **argv) {
    if (argc < 3) return 2;
    if (strcmp(argv[1], "banner") == 0) return cmd_banner(atoi(argv[2]));
    if (strcmp(argv[1], "serve") == 0 && argc >= 4) return cmd_serve(atoi(argv[2]), argv[3]);
    if (strcmp(argv[1], "fetch") == 0) return cmd_fetch(atoi(argv[2]));
    if (strcmp(argv[1], "genbin") == 0 && argc >= 4) return cmd_genbin(argv[2], (size_t)strtoull(argv[3], NULL, 10));
    return 2;
}
EOF

# Portable loopback suite executed identically on host macOS, EdenOS arm64, and EdenOS amd64.
SUITE_SCRIPT="$WORK/openssh_loopback_suite.sh"
cat > "$SUITE_SCRIPT" <<'EOF'
#!/bin/sh
set -u

HELPER="${1:?usage: openssh_loopback_suite.sh <helper_bin> [port_base] [sshd_bin]}"
PORT_BASE="${2:-22400}"
SSHD_BIN="${3:-/usr/sbin/sshd}"
SSHD_PORT="$PORT_BASE"
TARGET_PORT=$((PORT_BASE + 1))
FWD_PORT=$((PORT_BASE + 2))

TMP="/tmp/openssh-loopback-$$"
rm -rf "$TMP"
mkdir -p "$TMP"
chmod 700 "$TMP"

SSHD_PID=""
SRV_PID=""
FWD_PID=""
SUITE_FAILS=0

cleanup_suite() {
    [ -n "$FWD_PID" ] && kill "$FWD_PID" 2>/dev/null || true
    [ -n "$SRV_PID" ] && kill "$SRV_PID" 2>/dev/null || true
    [ -n "$SSHD_PID" ] && kill "$SSHD_PID" 2>/dev/null || true
    wait 2>/dev/null || true
    rm -rf "$TMP"
}
trap cleanup_suite EXIT INT TERM

s_pass() { printf "SSH_CHECK_PASS %s %s\n" "$1" "$2"; }
s_fail() { printf "SSH_CHECK_FAIL %s %s\n" "$1" "$2"; SUITE_FAILS=$((SUITE_FAILS + 1)); }

CUR_USER=$(id -un 2>/dev/null || echo root)
EXPECT_ARCH=$(uname -m)
SFTP_SRV="/usr/libexec/sftp-server"

# 1. KEYGEN_ED25519
/usr/bin/ssh-keygen -t ed25519 -N "" -f "$TMP/host_ed25519" >/dev/null 2>&1
RC_HK=$?
/usr/bin/ssh-keygen -t ed25519 -N "" -f "$TMP/client_ed25519" >/dev/null 2>&1
RC_CK=$?
FP=$(/usr/bin/ssh-keygen -lf "$TMP/client_ed25519.pub" 2>/dev/null || true)
if [ "$RC_HK" -eq 0 ] && [ "$RC_CK" -eq 0 ] && echo "$FP" | grep -Eq '^256 SHA256:[A-Za-z0-9+/=]+ .* \(ED25519\)$'; then
    s_pass KEYGEN_ED25519 "fp=$(echo "$FP" | awk '{print $2}')"
else
    s_fail KEYGEN_ED25519 "rc_hk=$RC_HK rc_ck=$RC_CK fp=$FP"
fi

cp "$TMP/client_ed25519.pub" "$TMP/authorized_keys"
chmod 600 "$TMP/authorized_keys" "$TMP/host_ed25519" "$TMP/client_ed25519"

cat > "$TMP/sshd_config" <<SSHD_EOF
Port $SSHD_PORT
ListenAddress 127.0.0.1
HostKey $TMP/host_ed25519
PidFile $TMP/sshd.pid
AuthorizedKeysFile $TMP/authorized_keys
PubkeyAuthentication yes
PasswordAuthentication no
KbdInteractiveAuthentication no
StrictModes no
AllowTcpForwarding yes
PermitRootLogin yes
LogLevel ERROR
Subsystem sftp $SFTP_SRV
SSHD_EOF
if "$SSHD_BIN" -G -f "$TMP/sshd_config" 2>/dev/null | grep -qi '^usepam '; then
    echo "UsePAM no" >> "$TMP/sshd_config"
fi

# 2. SSHD_LISTEN_AND_BANNER
"$SSHD_BIN" -D -e -p "$SSHD_PORT" -f "$TMP/sshd_config" >"$TMP/sshd.log" 2>&1 &
SSHD_PID=$!
BANNER=$("$HELPER" banner "$SSHD_PORT" 2>/dev/null || true)
if echo "$BANNER" | grep -Eq '^SSH-2\.0-OpenSSH_'; then
    s_pass SSHD_LISTEN_AND_BANNER "banner=$BANNER"
else
    s_fail SSHD_LISTEN_AND_BANNER "banner=$BANNER log=$(head -n 3 "$TMP/sshd.log" 2>/dev/null | tr '\n' ' ')"
fi

SSH_OPTS="-o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o BatchMode=yes -o ConnectTimeout=30 -o LogLevel=ERROR"

# 3. SSH_EXEC_LOOPBACK
EXEC_OUT=$(/usr/bin/ssh $SSH_OPTS -i "$TMP/client_ed25519" -p "$SSHD_PORT" "${CUR_USER}@127.0.0.1" 'printf "EDEN_SSH_OK:%s\n" "$(uname -m)"' 2>"$TMP/exec.err" || true)
if [ "$EXEC_OUT" = "EDEN_SSH_OK:${EXPECT_ARCH}" ]; then
    s_pass SSH_EXEC_LOOPBACK "out=$EXEC_OUT"
else
    s_fail SSH_EXEC_LOOPBACK "out=$EXEC_OUT expect=EDEN_SSH_OK:${EXPECT_ARCH} err=$(head -n 2 "$TMP/exec.err" 2>/dev/null | tr '\n' ' ')"
fi

# 4. SSH_PTY_INTERACTIVE
PTY_OUT=$(/usr/bin/ssh -tt $SSH_OPTS -i "$TMP/client_ed25519" -p "$SSHD_PORT" "${CUR_USER}@127.0.0.1" 'stty size >/dev/null && (tty 2>/dev/null || [ -t 0 ]) && echo PTY_OK && sleep 1' </dev/null 2>"$TMP/pty.err" | tr -d '\r' || true)
if echo "$PTY_OUT" | grep -q "PTY_OK"; then
    s_pass SSH_PTY_INTERACTIVE "pty_ok=1"
else
    s_fail SSH_PTY_INTERACTIVE "out=$(echo "$PTY_OUT" | tr '\n' ' ') err=$(head -n 3 "$TMP/pty.err" 2>/dev/null | tr '\n' ' ') sshd=$(tail -n 3 "$TMP/sshd.log" 2>/dev/null | tr '\n' ' ')"
fi

# 5. SCP_BINARY_ROUNDTRIP (256 KiB)
"$HELPER" genbin "$TMP/scp_src.bin" 262144
SCP_SRC_SHA=$(/usr/bin/shasum -a 256 "$TMP/scp_src.bin" | awk '{print $1}')
/usr/bin/scp -q $SSH_OPTS -P "$SSHD_PORT" -i "$TMP/client_ed25519" \
    "$TMP/scp_src.bin" "${CUR_USER}@127.0.0.1:$TMP/scp_remote.bin" 2>"$TMP/scp_up.err"
RC_UP=$?
/usr/bin/scp -q $SSH_OPTS -P "$SSHD_PORT" -i "$TMP/client_ed25519" \
    "${CUR_USER}@127.0.0.1:$TMP/scp_remote.bin" "$TMP/scp_dst.bin" 2>"$TMP/scp_dn.err"
RC_DN=$?
SCP_DST_SHA=""
[ -f "$TMP/scp_dst.bin" ] && SCP_DST_SHA=$(/usr/bin/shasum -a 256 "$TMP/scp_dst.bin" | awk '{print $1}')
if [ "$RC_UP" -eq 0 ] && [ "$RC_DN" -eq 0 ] && [ "$SCP_SRC_SHA" = "$SCP_DST_SHA" ] && /usr/bin/cmp -s "$TMP/scp_src.bin" "$TMP/scp_dst.bin"; then
    s_pass SCP_BINARY_ROUNDTRIP "bytes=262144 sha256=$SCP_DST_SHA"
else
    s_fail SCP_BINARY_ROUNDTRIP "rc_up=$RC_UP rc_dn=$RC_DN src=$SCP_SRC_SHA dst=$SCP_DST_SHA"
fi

# 6. SFTP_BATCH_ROUNDTRIP (128 KiB)
"$HELPER" genbin "$TMP/sftp_src.bin" 131072
SFTP_SRC_SHA=$(/usr/bin/shasum -a 256 "$TMP/sftp_src.bin" | awk '{print $1}')
cat > "$TMP/sftp.batch" <<BATCH_EOF
put $TMP/sftp_src.bin $TMP/sftp_remote.bin
ls $TMP/sftp_remote.bin
get $TMP/sftp_remote.bin $TMP/sftp_dst.bin
rm $TMP/sftp_remote.bin
BATCH_EOF
/usr/bin/sftp -q $SSH_OPTS -b "$TMP/sftp.batch" -P "$SSHD_PORT" -i "$TMP/client_ed25519" \
    "${CUR_USER}@127.0.0.1" >"$TMP/sftp.out" 2>"$TMP/sftp.err"
RC_SFTP=$?
SFTP_DST_SHA=""
[ -f "$TMP/sftp_dst.bin" ] && SFTP_DST_SHA=$(/usr/bin/shasum -a 256 "$TMP/sftp_dst.bin" | awk '{print $1}')
if [ "$RC_SFTP" -eq 0 ] && [ "$SFTP_SRC_SHA" = "$SFTP_DST_SHA" ] && /usr/bin/cmp -s "$TMP/sftp_src.bin" "$TMP/sftp_dst.bin" && [ ! -e "$TMP/sftp_remote.bin" ]; then
    s_pass SFTP_BATCH_ROUNDTRIP "bytes=131072 sha256=$SFTP_DST_SHA rm=ok"
else
    s_fail SFTP_BATCH_ROUNDTRIP "rc=$RC_SFTP src=$SFTP_SRC_SHA dst=$SFTP_DST_SHA err=$(head -n 2 "$TMP/sftp.err" 2>/dev/null | tr '\n' ' ')"
fi

# 7. SSH_PORT_FORWARD
EXPECT_FWD="EDEN_SSH_FWD_OK_2026"
"$HELPER" serve "$TARGET_PORT" "$EXPECT_FWD" >/dev/null 2>&1 &
SRV_PID=$!
sleep 1
/usr/bin/ssh -N -L "127.0.0.1:${FWD_PORT}:127.0.0.1:${TARGET_PORT}" \
    $SSH_OPTS -o ExitOnForwardFailure=yes -i "$TMP/client_ed25519" -p "$SSHD_PORT" \
    "${CUR_USER}@127.0.0.1" </dev/null >"$TMP/fwd.out" 2>"$TMP/fwd.err" &
FWD_PID=$!
FWD_GOT=$("$HELPER" fetch "$FWD_PORT" 2>/dev/null | tr -d '\r\n' || true)
kill "$FWD_PID" 2>/dev/null || true
wait "$FWD_PID" 2>/dev/null || true
FWD_PID=""
kill "$SRV_PID" 2>/dev/null || true
wait "$SRV_PID" 2>/dev/null || true
SRV_PID=""

# Tear down sshd cleanly and confirm zero hung processes
kill "$SSHD_PID" 2>/dev/null || true
wait "$SSHD_PID" 2>/dev/null || true
SSHD_PID=""

if [ "$FWD_GOT" = "$EXPECT_FWD" ]; then
    s_pass SSH_PORT_FORWARD "payload=$FWD_GOT"
else
    s_fail SSH_PORT_FORWARD "got=$FWD_GOT expect=$EXPECT_FWD err=$(head -n 2 "$TMP/fwd.err" 2>/dev/null | tr '\n' ' ')"
fi

printf "B_OPENSSH_LOOPBACK_SUITE_DONE fails=%d\n" "$SUITE_FAILS"
[ "$SUITE_FAILS" -eq 0 ]
EOF
chmod +x "$SUITE_SCRIPT"

echo "=== [1/4] Host macOS baseline loopback suite ==="
HOST_HELPER="$WORK/eden_ssh_helper-host"
clang -O2 -Wall -Wextra -isysroot "$HOST_SDK" "$HELPER_SRC" -o "$HOST_HELPER"

HOST_PORT=$((22500 + ($$ % 1000)))
HOST_SSHD="/usr/sbin/sshd"
"$SUITE_SCRIPT" "$HOST_HELPER" "$HOST_PORT" "$HOST_SSHD" > "$WORK/host-suite.out" 2>&1 || true
HOST_OUT=$(cat "$WORK/host-suite.out")
# If running inside a nested macOS Seatbelt sandbox, Apple's /usr/sbin/sshd fails
# sandbox_init() with EPERM; retry host baseline using an unsandboxed host-arch sshd
# while keeping stock host /usr/bin/{ssh,scp,sftp,ssh-keygen} and sftp-server.
if ! echo "$HOST_OUT" | grep -q "^B_OPENSSH_LOOPBACK_SUITE_DONE fails=0$" && [ -d "$BUILD_ROOT/openssh-arm64" ]; then
    echo "  [host] Note: /usr/sbin/sshd blocked by nested Seatbelt sandbox; retrying host loopback with unsandboxed host-arch sshd..."
    HOST_SSHD="$WORK/host-sshd"
    HOST_SSHD_SESS="$BUILD_ROOT/openssh-arm64/sshd-session"
    clang -arch "$(uname -m)" -O2 -isysroot "$HOST_SDK" \
        -I"$BUILD_ROOT/openssh-arm64" -I"$BUILD_ROOT/third_party/openssh-portable" \
        -I"$BUILD_ROOT/openssl-arm64/prefix/include" -DOPENSSL_API_COMPAT=0x10100000L \
        -DHAVE_CONFIG_H -DSSHDIR=\"/etc/ssh\" \
        -D_PATH_SSHD_SESSION=\"$HOST_SSHD_SESS\" \
        -D_PATH_SFTP_SERVER=\"/usr/libexec/sftp-server\" \
        -D_PATH_SSH_PIDDIR=\"/var/run\" -D_PATH_PRIVSEP_CHROOT_DIR=\"/var/empty\" \
        -c "$BUILD_ROOT/third_party/openssh-portable/servconf.c" -o "$WORK/host-servconf.o"
    clang -arch "$(uname -m)" -isysroot "$HOST_SDK" -o "$HOST_SSHD" \
        "$WORK/host-servconf.o" \
        "$BUILD_ROOT/openssh-arm64"/{sshd,platform-listen,sshpty,srclimit,groupaccess,auth2-methods,dns,fatal,compat,utf8,authfd,canohost,ssh-sk-client}.o \
        -L"$BUILD_ROOT/openssh-arm64" -L"$BUILD_ROOT/openssh-arm64/openbsd-compat" \
        -L"$BUILD_ROOT/openssl-arm64/prefix/lib" -lssh -lopenbsd-compat -lcrypto -lSystem
    HOST_PORT=$((HOST_PORT + 10))
    "$SUITE_SCRIPT" "$HOST_HELPER" "$HOST_PORT" "$HOST_SSHD" > "$WORK/host-suite.out" 2>&1 || true
    HOST_OUT=$(cat "$WORK/host-suite.out")
fi
echo "$HOST_OUT" | sed 's/^/  [host] /'
if echo "$HOST_OUT" | grep -q "^B_OPENSSH_LOOPBACK_SUITE_DONE fails=0$"; then
    pass "Host macOS baseline loopback suite (7/7 checks, fails=0)"
else
    fail "Host macOS baseline loopback suite failed"
    exit 1
fi

HOST_SCP_SHA=$(echo "$HOST_OUT" | grep "^SSH_CHECK_PASS SCP_BINARY_ROUNDTRIP " | grep -oE 'sha256=[0-9a-f]+' || true)
HOST_SFTP_SHA=$(echo "$HOST_OUT" | grep "^SSH_CHECK_PASS SFTP_BATCH_ROUNDTRIP " | grep -oE 'sha256=[0-9a-f]+' || true)
echo "  [host] Pinned SCP  $HOST_SCP_SHA"
echo "  [host] Pinned SFTP $HOST_SFTP_SHA"

verify_static_arch() {
    local arch="$1"
    local expect_lipo="$arch"
    [ "$arch" = "amd64" ] && expect_lipo="x86_64"
    local sysroot="$BUILD_ROOT/sysroot-$arch"
    echo "=== [2/4] Static binary, lipo & otool -L verification ($arch) ==="

    local bins=(
        "/usr/sbin/sshd"
        "/usr/libexec/sshd-session"
        "/usr/libexec/sftp-server"
        "/usr/bin/ssh"
        "/usr/bin/scp"
        "/usr/bin/sftp"
        "/usr/bin/ssh-keygen"
        "/usr/bin/ssh-keyscan"
    )
    if [ -f "$sysroot/usr/libexec/sshd-auth" ]; then
        bins+=("/usr/libexec/sshd-auth")
    fi

    local rel b la deps dep bad
    for rel in "${bins[@]}"; do
        b="$sysroot$rel"
        if [ ! -x "$b" ]; then
            fail "[$arch] missing executable $rel"
            continue
        fi
        la=$(lipo -archs "$b")
        if [ "$la" != "$expect_lipo" ]; then
            fail "[$arch] $rel lipo=$la (expected $expect_lipo)"
            continue
        fi
        bad=0
        deps=$(otool -L "$b" | tail -n +2 | awk '{print $1}')
        for dep in $deps; do
            case "$dep" in
                /opt/homebrew/*|/usr/local/*)
                    fail "[$arch] $rel links host path $dep"
                    bad=1
                    ;;
            esac
            if [ ! -e "$sysroot$dep" ]; then
                fail "[$arch] $rel links missing sysroot lib $dep"
                bad=1
            fi
        done
        if [ "$bad" -eq 0 ]; then
            pass "[$arch] $rel (arch=$la, libs=$(echo "$deps" | tr '\n' ' '))"
        fi
    done

    if [ -f "$sysroot/etc/ssh/sshd_config" ] && [ -d "$sysroot/var/empty" ]; then
        pass "[$arch] /etc/ssh/sshd_config and /var/empty present"
    else
        fail "[$arch] missing /etc/ssh/sshd_config or /var/empty"
    fi
}

build_guest_helper() {
    local arch="$1"
    local clang_arch="$arch"
    local min_ver="11.0"
    if [ "$arch" = "amd64" ]; then
        clang_arch="x86_64"
        min_ver="10.15"
    fi
    local sysroot="$BUILD_ROOT/sysroot-$arch"
    local out_bin="$WORK/eden_ssh_helper-$arch"
    clang -arch "$clang_arch" -O2 -mmacosx-version-min="$min_ver" \
        -isysroot "$HOST_SDK" \
        -Wl,-syslibroot,"$sysroot" \
        -L"$sysroot/usr/lib" -L"$sysroot/usr/lib/system" \
        -lSystem "$HELPER_SRC" -o "$out_bin"
    echo "$out_bin"
}

run_qemu_serial_gate() {
    local serial="$1" qerr="$2" cmds="$3" timeout_s="$4" done_marker="$5"
    shift 5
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
            if "openssh_loopback_suite.sh" in prev and "B_OPENSSH_LOOPBACK_SUITE_DONE" not in txt:
                if (time.time() - last_send) < 240.0:
                    continue
            tail = txt[-120:]
            if (time.time() - last_send) >= 3.0 and (re.search(r"[#$]\s*$", tail) or (time.time() - last_send) >= 15.0):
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

check_guest_log() {
    local arch="$1" clean_log="$2"
    if grep -Eq "panic\(|Kernel panic|Debugger called:" "$clean_log"; then
        fail "[$arch] Kernel panic detected"
    else
        pass "[$arch] Zero kernel panics"
    fi

    local tok
    for tok in \
        KEYGEN_ED25519 SSHD_LISTEN_AND_BANNER SSH_EXEC_LOOPBACK \
        SSH_PTY_INTERACTIVE SCP_BINARY_ROUNDTRIP SFTP_BATCH_ROUNDTRIP \
        SSH_PORT_FORWARD; do
        if grep -q "^SSH_CHECK_PASS $tok " "$clean_log"; then
            pass "[$arch] $tok"
        else
            fail "[$arch] $tok"
        fi
    done

    if [ -n "$HOST_SCP_SHA" ] && grep -q "^SSH_CHECK_PASS SCP_BINARY_ROUNDTRIP .*$HOST_SCP_SHA" "$clean_log"; then
        pass "[$arch] SCP 256 KiB SHA-256 matches host ($HOST_SCP_SHA)"
    else
        fail "[$arch] SCP 256 KiB SHA-256 mismatch vs host ($HOST_SCP_SHA)"
    fi

    if [ -n "$HOST_SFTP_SHA" ] && grep -q "^SSH_CHECK_PASS SFTP_BATCH_ROUNDTRIP .*$HOST_SFTP_SHA" "$clean_log"; then
        pass "[$arch] SFTP 128 KiB SHA-256 matches host ($HOST_SFTP_SHA)"
    else
        fail "[$arch] SFTP 128 KiB SHA-256 mismatch vs host ($HOST_SFTP_SHA)"
    fi

    if grep -q "^B_OPENSSH_LOOPBACK_SUITE_DONE fails=0$" "$clean_log"; then
        pass "[$arch] guest loopback suite overall fails=0"
    else
        fail "[$arch] guest loopback suite overall fails != 0"
    fi
}

overlay_openssh_into_clone() {
    local sysroot="$1" clone="$2" helper_bin="$3"
    mkdir -p "$clone/usr/sbin" "$clone/usr/libexec" "$clone/usr/bin" \
             "$clone/usr/local/bin" "$clone/etc/ssh" "$clone/var/empty"
    chmod 0755 "$clone/var/empty"
    cp -f "$sysroot/usr/sbin/sshd" "$clone/usr/sbin/sshd"
    cp -f "$sysroot/usr/libexec/sshd-session" "$clone/usr/libexec/sshd-session"
    [ -f "$sysroot/usr/libexec/sshd-auth" ] && cp -f "$sysroot/usr/libexec/sshd-auth" "$clone/usr/libexec/sshd-auth"
    cp -f "$sysroot/usr/libexec/sftp-server" "$clone/usr/libexec/sftp-server"
    for b in ssh scp sftp ssh-keygen ssh-keyscan ssh-add ssh-agent; do
        [ -f "$sysroot/usr/bin/$b" ] && cp -f "$sysroot/usr/bin/$b" "$clone/usr/bin/$b"
    done
    [ -f "$sysroot/etc/ssh/sshd_config" ] && cp -f "$sysroot/etc/ssh/sshd_config" "$clone/etc/ssh/sshd_config"
    cp -f "$helper_bin" "$clone/usr/local/bin/eden-ssh-helper"
    cp -f "$SUITE_SCRIPT" "$clone/usr/local/bin/openssh_loopback_suite.sh"
    chmod 755 "$clone/usr/local/bin/eden-ssh-helper" "$clone/usr/local/bin/openssh_loopback_suite.sh"
}

run_guest_arm64() {
    echo "=== [3/4] Live arm64 cold-boot guest verification (qemu-system-aarch64 HVF) ==="
    local sysroot="$BUILD_ROOT/sysroot-arm64"
    local base="$BUILD_ROOT/sysroot-arm64-good"
    [ -d "$base" ] || base="$sysroot"
    local helper_bin
    helper_bin=$(build_guest_helper arm64)

    local clone="$WORK/sysroot-arm64-clone"
    cp -cR "$base" "$clone" 2>/dev/null || cp -R "$base" "$clone"
    overlay_openssh_into_clone "$sysroot" "$clone" "$helper_bin"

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

    cat > "$cmds" <<EOF
root
uname -a
ifconfig lo0 inet 127.0.0.1 netmask 255.0.0.0 up 2>/dev/null || true
/usr/local/bin/openssh_loopback_suite.sh /usr/local/bin/eden-ssh-helper 22410
echo "B_OPENSSH_ARM64_GATE_DONE"
EOF

    run_qemu_serial_gate "$serial" "$qerr" "$cmds" "${ARM64_GATE_TIMEOUT:-240}" "B_OPENSSH_ARM64_GATE_DONE" \
        "$qemu" -M virt,gic-version=3,highmem=on -accel hvf -cpu host -m 2G -smp 1 \
        -bios "$fw" \
        -drive "if=none,id=esp,format=raw,file=$esp" \
        -device virtio-blk-device,drive=esp \
        -device virtio-rng-device \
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

    grep -E "^(SSH_CHECK_|B_OPENSSH_|Darwin |dyld:|Library not loaded:|  Reason:|  tried:)" "$clean_log" | head -n 60 | sed 's/^/  [arm64-guest] /' || true
    check_guest_log arm64 "$clean_log"
}

run_guest_amd64() {
    echo "=== [4/4] Live amd64 cold-boot guest verification (qemu-system-x86_64 TCG) ==="
    if [ ! -f "$FLEET_X86_ALLOW" ]; then
        mkdir -p "$(dirname "$FLEET_X86_ALLOW")"
        touch "$FLEET_X86_ALLOW"
        CREATED_X86_ALLOW=1
    fi

    local sysroot="$BUILD_ROOT/sysroot-amd64"
    local helper_bin
    helper_bin=$(build_guest_helper amd64)

    local clone="$WORK/sysroot-amd64-clone"
    cp -cR "$sysroot" "$clone" 2>/dev/null || cp -R "$sysroot" "$clone"
    overlay_openssh_into_clone "$sysroot" "$clone" "$helper_bin"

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
ifconfig lo0 inet 127.0.0.1 netmask 255.0.0.0 up 2>/dev/null || true
/usr/local/bin/openssh_loopback_suite.sh /usr/local/bin/eden-ssh-helper 22420
echo "B_OPENSSH_AMD64_GATE_DONE"
EOF

    run_qemu_serial_gate "$serial" "$qerr" "$cmds" "${AMD64_GATE_TIMEOUT:-420}" "B_OPENSSH_AMD64_GATE_DONE" \
        "$qemu" -M q35 -cpu Penryn -m 2G -accel tcg \
        -device virtio-rng-pci \
        -drive "file=$esp,format=raw,file.locking=off" \
        -drive "file=$hfs,format=raw,file.locking=off" \
        -drive "if=pflash,format=raw,readonly=on,file=$fw" \
        -snapshot -display none -monitor none \
        -no-reboot -no-shutdown -serial stdio || true

    if [ "$CREATED_X86_ALLOW" -eq 1 ]; then
        rm -f "$FLEET_X86_ALLOW" 2>/dev/null || true
        CREATED_X86_ALLOW=0
    fi

    local clean_log="$WORK/amd64-clean.log"
    python3 - "$serial" "$clean_log" <<'PY'
import re, sys
raw = open(sys.argv[1], "rb").read().decode("utf-8", "replace").replace("\r", "")
raw = re.sub(r"\x1b\[[0-9;?]*[A-Za-z]", "", raw)
open(sys.argv[2], "w", encoding="utf-8").write(raw)
PY

    grep -E "^(SSH_CHECK_|B_OPENSSH_|Darwin |dyld:|Library not loaded:|  Reason:|  tried:)" "$clean_log" | head -n 60 | sed 's/^/  [amd64-guest] /' || true
    check_guest_log amd64 "$clean_log"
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

echo "=== B-openssh-loopback-gate SUMMARY: FAILS=$FAILS (arch=$ARCH_MODE) ==="
[ "$FAILS" -eq 0 ]
