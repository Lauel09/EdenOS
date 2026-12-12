#!/bin/sh
# B8 HTTPS probe: bring the guest net up, then curl and git over HTTPS.
# Host reference: tools/tests/B8-https.host.txt (B8_HTTPS_HOST=1 run).
# Usage: B8-https-probe.sh curl|git [--check]
set -u
LC_ALL=C
LANG=C
export LC_ALL LANG
MODE=${1:-curl}
CHECK=${2:-}
GIT=${GIT:-git}
URL=${B8_HTTPS_URL:-https://example.com}
GITURL=${B8_GIT_HTTPS_URL:-https://gitlab.com/gitlab-org/gitlab-foss.git}
GITHUB_URL=${B8_GIT_GITHUB_URL:-https://github.com/git/git.git}
HOSTREF=${B8_HTTPS_HOSTREF:-/usr/local/share/B8/https-probe.host.txt}
HOST=${B8_HTTPS_HOST:-0}
CAFILE=${B8_HTTPS_CAFILE:-/etc/ssl/cert.pem}
T=/tmp/b8-https.$$
NETLOG=/tmp/b8-net.log

net_up() {
    [ "$HOST" = 1 ] && return 0
    if [ ! -e /tmp/b8-net-up ]; then
        _w=0
        until net_ready || [ "$_w" -ge 15 ]; do
            _w=$((_w + 1))
            sleep 1
        done
        if net_ready; then
            echo "B8-NET-READY waited=${_w}s"
        else
            if [ -x /usr/local/bin/B1-netprobe ]; then
                /usr/local/bin/B1-netprobe > "$NETLOG" 2>&1
                echo "B8-NET-RC=$? netprobe"
                awk '/^B1-(CHECK|DHCP|STATIC|RESOLV)/' "$NETLOG" | head -12
            else
                echo "B8-NET-RC=missing B1-netprobe"
            fi
            _w=0
            until net_ready || [ "$_w" -ge 10 ]; do
                _w=$((_w + 1))
                sleep 1
            done
            echo "B8-NET-READY waited=${_w}s after netprobe"
        fi
        _dns=$(awk -F'dns=' '/^B1-CHECK dhcp/ {split($2, a, " "); print a[1]; exit}' "$NETLOG" 2>/dev/null)
        if [ -n "$_dns" ] && ! awk -v d="$_dns" '$1=="nameserver" && $2==d {f=1} END{exit !f}' /etc/resolv.conf 2>/dev/null; then
            echo "B8-NET-RESOLV-FIX $_dns (dhcp lease dns)"
            printf 'nameserver %s\n' "$_dns" > /etc/resolv.conf 2>/dev/null
        fi
        if ! grep -q '^nameserver ' /etc/resolv.conf 2>/dev/null; then
            echo "B8-NET-FALLBACK resolv.conf empty; 10.0.2.3 (B1 documented QEMU user-net DNS)"
            printf 'nameserver 10.0.2.3\n' > /etc/resolv.conf 2>/dev/null
        fi
        : > /tmp/b8-net-up
    fi
    if [ -x /usr/sbin/ifconfig ]; then
        /usr/sbin/ifconfig en0 2>/dev/null | awk '/inet |flags=/' | sed 's/^/B8-IFACE /' | head -3
    fi
    awk '{print "B8-RESOLV " $0}' /etc/resolv.conf 2>/dev/null | head -3
    return 0
}

net_ready() {
    if [ -x /usr/sbin/ifconfig ] && /usr/sbin/ifconfig en0 2>/dev/null | grep -q 'inet '; then
        grep -q '^nameserver ' /etc/resolv.conf 2>/dev/null && return 0
    fi
    return 1
}

# The guest resolver intermittently fails (B1 bug); a resolve error retries.
curl_try() {
    _opt=$1
    _n=0
    while :; do
        _code=$(curl -sS $_opt --cacert "$CAFILE" -o /dev/null -w '%{http_code}' "$URL" 2>"$T.err")
        _rc=$?
        [ "$_rc" -ne 6 ] && [ "$_rc" -ne 7 ] && break
        _n=$((_n + 1))
        [ "$_n" -ge 8 ] && break
        echo "B8-CURL-RETRY rc=$_rc try=$_n"
        sleep 1
    done
}

run() {
    case $MODE in
    curl)
        echo "B8-CURL-VER $(curl --version 2>/dev/null | head -1)"
        net_up
        curl_try ""
        echo "B8-CURL-VERIFY=$_code"
        if [ "$_rc" -ne 0 ]; then
            echo "B8-CURL-EXIT rc=$_rc opt=verify"
            grep -v '^\[EDEN-UNIMPL\]' "$T.err" | head -4
            curl -sS -v --cacert "$CAFILE" -o /dev/null "$URL" 2>&1 >/dev/null |
                grep -v '^\[EDEN-UNIMPL\]' | tail -6 | sed 's/^/B8-CURL-VERBOSE /'
            for _cs in ECDHE-ECDSA-AES256-GCM-SHA384 ECDHE-RSA-AES256-GCM-SHA384 ECDHE-ECDSA-AES128-GCM-SHA256; do
                _c2=$(curl -sS --cacert "$CAFILE" --ciphers "$_cs" -o /dev/null -w '%{http_code}' "$URL" 2>/dev/null)
                echo "B8-CURL-CIPHER $_cs code=$_c2"
            done
            if [ -x /usr/local/bin/B8-tlsprobe ]; then
                /usr/local/bin/B8-tlsprobe 2>&1 |
                    grep -v '^\[EDEN-UNIMPL\]' | head -12 | sed 's/^/B8-TLS /'
            fi
        fi
        rm -f "$T.err"
        # Diagnostic only: SecureTransport's libcurl does not send SNI when
        # hostname verification is off, so SNI-required servers reject -k.
        _k=$(curl -sS -k -o /dev/null -w '%{http_code}' "$URL" 2>/dev/null)
        echo "B8-CURL-INSECURE-DIAG=$_k"
        _gh=$(curl -sS --cacert "$CAFILE" -o /dev/null -w '%{http_code}' https://github.com/ 2>/dev/null)
        echo "B8-CURL-GITHUB-DIAG=$_gh"
        ;;
    git)
        net_up
        _w=0
        until curl -sS -o /dev/null -w '%{http_code}' "$GITURL" >/dev/null 2>&1 || [ "$_w" -ge 10 ]; do
            _w=$((_w + 1))
            sleep 1
        done
        echo "B8-GIT-WARM waited=${_w}s"
        _n=0
        while :; do
            _out=$(HOME=/tmp GIT_SSL_CAINFO="$CAFILE" "$GIT" ls-remote "$GITURL" HEAD 2>"$T.err")
            _rc=$?
            [ "$_rc" -eq 0 ] && break
            _n=$((_n + 1))
            [ "$_n" -ge 15 ] && break
            echo "B8-GIT-RETRY rc=$_rc try=$_n"
            sleep 1
        done
        if [ "$_rc" -eq 0 ] && [ -n "$_out" ]; then
            echo "B8-GIT-HTTPS=OK"
        else
            echo "B8-GIT-HTTPS=FAIL rc=$_rc"
            grep -v '^\[EDEN-UNIMPL\]' "$T.err" | head -6
        fi
        _gout=$(HOME=/tmp GIT_SSL_CAINFO="$CAFILE" "$GIT" ls-remote "$GITHUB_URL" HEAD 2>/dev/null)
        if [ $? -eq 0 ] && [ -n "$_gout" ]; then
            echo "B8-GIT-GITHUB-DIAG=OK"
        else
            echo "B8-GIT-GITHUB-DIAG=FAIL"
        fi
        rm -f "$T.err"
        ;;
    esac
}

if [ "$CHECK" = --check ]; then
    run > "$T.out" 2>&1
    case $MODE in
    curl) PAT='^B8-CURL-(VERIFY|EXIT)' ;;
    git) PAT='^B8-GIT-HTTPS=' ;;
    *) PAT='.' ;;
    esac
    if [ ! -f "$HOSTREF" ]; then
        echo "B8-HTTPS-DIFF no host reference at $HOSTREF"
        cat "$T.out"
        rm -f "$T.out"
        exit 1
    fi
    _want=$(awk -v pat="$PAT" '$0 ~ pat' "$HOSTREF")
    _got=$(awk -v pat="$PAT" '$0 ~ pat' "$T.out")
    if [ "$_want" = "$_got" ] && [ -n "$_got" ]; then
        echo B8-HTTPS-OK
        rm -f "$T.out"
        exit 0
    fi
    echo B8-HTTPS-DIFF
    printf 'want: %s\ngot:  %s\n' "$_want" "$_got"
    cat "$T.out"
    rm -f "$T.out"
    exit 1
else
    run
fi
