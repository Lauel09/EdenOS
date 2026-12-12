#!/bin/sh
name=$1
exp=/usr/local/share/diff-cf/$name.txt
tmp=/tmp/diffcf-$name.out
/usr/local/bin/$name > "$tmp" 2>/dev/null
rc=$?
if [ $rc -ne 0 ]; then
    echo "DIFFCF $name FAIL rc=$rc"
    cat "$tmp"
    exit 1
fi
e=$(cat "$exp")
g=$(cat "$tmp")
if [ "$e" = "$g" ]; then
    echo "DIFFCF $name PASS"
    exit 0
fi
echo "DIFFCF $name FAIL"
awk 'NR==FNR{want[FNR]=$0; n=FNR; next} {have[FNR]=$0; m=FNR} END{for(i=1;i<=(n>m?n:m);i++){w=(i<=n?want[i]:"<none>"); h=(i<=m?have[i]:"<none>"); if(w!=h){printf "line %d exp=[%s] got=[%s]\n", i, w, h; c++; if(c>=8) break}}}' "$exp" "$tmp"
exit 1
