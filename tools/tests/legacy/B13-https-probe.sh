#!/bin/sh
set -u
LC_ALL=C
LANG=C
export LC_ALL LANG
CHECK=${1:-}
if [ "${B13_HOST:-0}" = 1 ]; then
    IP=${B13_IP:-127.0.0.1}
else
    IP=${B13_IP:-10.0.2.2}
fi
CAFILE=${B13_CAFILE:-/etc/ssl/cert.pem}
GIT=${GIT:-git}
export GIT_SSL_CAINFO=$CAFILE
P_GOOD=${B13_PORT_GOOD:-23443}
P_WRONG=${B13_PORT_WRONGHOST:-23444}
P_EXP=${B13_PORT_EXPIRED:-23445}
P_UNK=${B13_PORT_UNKNOWNCA:-23446}
T=/tmp/b13.$$
mkdir -p "$T"
trap 'rm -rf "$T"' EXIT INT TERM
norm() {
    sed -e "s/127\.0\.0\.1:[0-9][0-9]*/IP:P/g" -e "s/10\.0\.2\.2:[0-9][0-9]*/IP:P/g" \
        -e "s/127\.0\.0\.1/IP/g" -e "s/10\.0\.2\.2/IP/g" -e "s/[[:space:]][[:space:]]*/ /g" \
        -e 's/^[[:space:]]*//' -e 's/[[:space:]]*$//'
}
net_up() {
    [ "${B13_HOST:-0}" = 1 ] && return 0
    _w=0
    while [ "$_w" -lt 120 ]; do
        if ifconfig en0 2>/dev/null | grep -q 'inet '; then
            echo "B13-NET waited=${_w}s"
            return 0
        fi
        _w=$((_w + 1))
        sleep 1
    done
    echo "B13-NET FAIL no inet on en0 after 120s"
    return 1
}
curl_case() {
    _name=$1
    _port=$2
    : > "$T/body"
    _out=$(curl -sS --cacert "$CAFILE" --max-time 15 -o "$T/body" -w '%{http_code}' "https://$IP:$_port/" 2>"$T/err")
    _rc=$?
    _body=$(head -1 "$T/body" 2>/dev/null | tr -d '\r\n')
    _err=$(grep -o 'curl: ([0-9]*) .*' "$T/err" 2>/dev/null | head -1 | sed 's/^curl: ([0-9]*) //' | norm)
    [ -n "$_err" ] || _err=none
    printf 'B13-CURL %s rc=%s code=%s body=%s err=%s\n' "$_name" "$_rc" "$_out" "${_body:-none}" "$_err"
}
git_case() {
    _name=$1
    _port=$2
    _out=$(HOME=/tmp "$GIT" ls-remote "https://$IP:$_port/repo.git" HEAD 2>"$T/err")
    _rc=$?
    if [ -n "$_out" ]; then
        _o=$(printf '%s' "$_out" | awk '{print $2}')
        [ -n "$_o" ] || _o=HEAD
    else
        _o=none
    fi
    _err=$(sed -n "s/.*unable to access '[^']*': //p" "$T/err" | head -1 | norm)
    if [ -z "$_err" ]; then
        _err=$(grep -i 'fatal:\|certificate\|SSL' "$T/err" 2>/dev/null | head -1 | sed 's/^fatal: //' | norm)
    fi
    [ -n "$_err" ] || _err=none
    printf 'B13-GIT %s rc=%s out=%s err=%s\n' "$_name" "$_rc" "$_o" "$_err"
}
run() {
    net_up
    curl_case good "$P_GOOD"
    curl_case wronghost "$P_WRONG"
    curl_case expired "$P_EXP"
    curl_case unknownca "$P_UNK"
    git_case good "$P_GOOD"
    git_case wronghost "$P_WRONG"
    git_case expired "$P_EXP"
    git_case unknownca "$P_UNK"
}
keys() {
    awk '/^B13-(CURL|GIT) / {printf "%s", $2; for(i=1;i<=NF;i++){if($i ~ /^rc=/||$i ~ /^code=/||$i ~ /^out=/) printf " %s", $i} print ""}' "$1"
}
if [ "$CHECK" = --check ]; then
    HOSTREF=${B13_HOSTREF:-/usr/local/share/B13/https-probe.host.txt}
    run > "$T/out" 2>&1
    cat "$T/out"
    if [ -f "$HOSTREF" ]; then
        keys "$HOSTREF" > "$T/want"
    else
        cat > "$T/want" <<'B13EOF'
good rc=0 code=200
wronghost rc=60 code=000
expired rc=60 code=000
unknownca rc=60 code=000
good rc=0 out=HEAD
wronghost rc=128 out=none
expired rc=128 out=none
unknownca rc=128 out=none
B13EOF
    fi
    keys "$T/out" > "$T/got"
    _ws=$(cat "$T/want")
    _gs=$(cat "$T/got")
    if [ "$_ws" = "$_gs" ]; then
        echo B13-HTTPS-OK
    else
        echo B13-HTTPS-DIFF
        printf 'want: %s\ngot: %s\n' "$_ws" "$_gs"
        exit 1
    fi
else
    run
fi
