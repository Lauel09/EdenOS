#!/bin/sh
set -u
T=/tmp/h5health
rm -rf "$T"
mkdir -p "$T"
fail=0
ck() {
    if [ "$2" = "$3" ]; then
        echo "H5-$1: PASS"
    else
        echo "H5-$1: FAIL got=$2 want=$3"
        fail=1
    fi
}
echo "H5-HEALTH begin"
printf 'fg-line\n' > "$T/fg.out"
ck fg-file "$(cat "$T/fg.out")" "fg-line"
i=0
bgok=0
while [ $i -lt 3 ]; do
    ( echo bg1; sleep 1; echo bg2 ) > "$T/bg.out" 2>&1 & P=$!
    t=0
    while [ $t -lt 10 ] && kill -0 $P 2>/dev/null; do sleep 1; t=$((t+1)); done
    wait $P 2>/dev/null
    rc=$?
    if [ $rc -eq 0 ] && [ "$(cat "$T/bg.out")" = "bg1
bg2" ]; then bgok=$((bgok+1)); fi
    i=$((i+1))
done
ck bg-kill0-pattern "$bgok" "3"
( sleep 5 ) & P=$!
kill -0 $P 2>/dev/null; a=$?
kill -0 $P 2>/dev/null; b=$?
ck kill0-alive "$a/$b" "0/0"
kill -9 $P 2>/dev/null; wait $P 2>/dev/null; ck kill9-wait "$?" "137"
kill -0 $P 2>/dev/null; d=$?
if [ $d -ne 0 ]; then d=nonzero; else d=zero; fi
ck kill0-dead "$d" "nonzero"
( exit 7 ) & P=$!
wait $P 2>/dev/null; ck exit7 "$?" "7"
( sleep 1; echo inner-done ) > "$T/sl.out" 2>&1 & P=$!
wait $P 2>/dev/null; r=$?
ck sleep2-file "$r/$(cat "$T/sl.out")" "0/inner-done"
( sleep 5 ) & P=$!
kill -TERM $P 2>/dev/null; wait $P 2>/dev/null; ck sigterm-143 "$?" "143"
n=0
i=0
while [ $i -lt 20 ]; do :; n=$((n+1)); i=$((i+1)); done
ck forkloop "$n" "20"
if [ $fail -eq 0 ]; then echo "H5-HEALTHY"; else echo "H5-SICK"; fi
exit $fail
