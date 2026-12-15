#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
umask 022
HOST=${1:-10.0.2.2}
WSS_PORT=${2:-27373}
STREAM_PORT=${3:-27374}
if [ -x /usr/local/bin/B1-netprobe ]; then
    /usr/local/bin/B1-netprobe > /tmp/f73-net.log 2>&1
fi
i=0
until { [ -x /usr/sbin/ifconfig ] && /usr/sbin/ifconfig en0 2>/dev/null | grep -q 'inet '; } || [ $i -ge 30 ]; do
    i=$((i + 1))
    sleep 1
done
if ! grep -q '^nameserver ' /etc/resolv.conf 2>/dev/null; then
    printf 'nameserver 10.0.2.3\n' > /etc/resolv.conf
fi
out=/tmp/F73-tlsprobe.$$
rm -f /tmp/f73-blocks
F47_BLOCKDEBUG=/tmp/f73-blocks /usr/local/bin/F73-tlsprobe "$HOST" "$WSS_PORT" "$STREAM_PORT" /usr/local/share/f73/F73-server-cert.der > "$out" 2>&1
status=$?
if [ $status -ne 0 ]; then
    echo "F73-tlsprobe FAIL exit=$status"
    head -n 40 "$out"
    if [ -f /tmp/f73-blocks ]; then
        echo "F73-BLOCKDEBUG"
        tail -n 20 /tmp/f73-blocks
    fi
    rm -f "$out"
    exit 1
fi
if diff -u /usr/local/share/f73/F73-tlsprobe.host.txt "$out"; then
    echo "F73-GATE PASS"
    rm -f "$out"
    exit 0
fi
echo "F73-GATE FAIL"
rm -f "$out"
exit 1
