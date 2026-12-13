#!/bin/sh
set -u
echo TEST19-BEGIN
echo "TEST19-cat-known:"; head -2 /usr/local/share/B5/host.txt 2>&1
for m in "" f w; do
    /usr/local/share/B5/bin/B5flush $m > /tmp/f$m.out 2>&1
    echo "TEST19-flush-${m:-plain}-rc=$?"
    echo "TEST19-flush-${m:-plain}-file:"; cat /tmp/f$m.out 2>&1
done
echo "TEST19-flush-console:"; /usr/local/share/B5/bin/B5flush
( sleep 1; exit 7 ) & P=$!
wait $P; echo "TEST19-exit7-rc=$?"
( sleep 2; echo inner-done ) > /tmp/i.out 2>&1 & P=$!
wait $P; echo "TEST19-sleep2-rc=$?"; echo "TEST19-sleep2-file:"; cat /tmp/i.out 2>&1
( /opt/homebrew/bin/hello ) > /tmp/h.out 2>&1 & P=$!
wait $P; echo "TEST19-hello-rc=$?"; echo "TEST19-hello-file:"; cat /tmp/h.out 2>&1
echo "TEST19-hello-console:"; /opt/homebrew/bin/hello
echo TEST19-DONE
