#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
umask 022
rc=0
for probe in F63-predicate2 F63-filecoord F63-urlsession F63-stream F63-websocket; do
    out=/tmp/$probe.$$
    /usr/local/bin/$probe > "$out" 2>&1
    status=$?
    if [ $status -ne 0 ]; then
        echo "$probe FAIL exit=$status"
        head -n 40 "$out"
        rm -f "$out"
        rc=1
        continue
    fi
    if diff -u /usr/local/share/f63/$probe.host.txt "$out" > /tmp/$probe.diff.$$ 2>&1; then
        echo "$probe PASS"
    else
        echo "$probe FAIL diff:"
        head -n 40 /tmp/$probe.diff.$$
        rc=1
    fi
    rm -f "$out" /tmp/$probe.diff.$$
done
if [ $rc -eq 0 ]; then echo "F63-GATE PASS"; else echo "F63-GATE FAIL"; fi
exit $rc
