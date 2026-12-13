#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
WORK=${1:-/tmp/c37work}
MODE=${2:-run}
rm -rf "$WORK"; mkdir -p "$WORK" || exit 2

normalize() {
  sed -e "s|$HERE|@DIR@|g" \
      -e 's/dyld\[[0-9]*\]/dyld/g' \
      -e 's/0x[0-9a-fA-F][0-9a-fA-F]*/0xH/g' \
      -e 's|uname=Darwin/[^ ]*|uname=Darwin/V|' \
      -e 's|kern.osversion=[^ ]*|kern.osversion=V|' \
      -e 's|kern.osproductversion=[^ ]*|kern.osproductversion=V|' \
      -e 's/[[:space:]]*$//' "$1" | sed -n '1p'
}

classify() {
  if [ -e "$2" ]; then echo hang
  elif [ "$1" -eq 0 ]; then echo accept
  elif echo "$3" | grep -q 'dyld:'; then echo error
  elif [ "$1" -eq 137 ]; then echo kill
  elif [ "$1" -ge 128 ]; then echo crash
  else echo refuse; fi
}

run_all() {
  for bin in "$HERE"/C37-*; do
    [ -x "$bin" ] || continue
    name=$(basename "$bin")
    out="$WORK/$name.out"; to="$WORK/$name.timeout"
    rm -f "$out" "$to"
    sh -c 'exec "$0"' "$bin" > "$out" 2>&1 &
    pid=$!
    ( sleep 8; : > "$to"; kill -9 "$pid" 2>/dev/null ) >/dev/null 2>&1 &
    w=$!
    wait "$pid"; rc=$?
    kill "$w" 2>/dev/null
    msg=$(normalize "$out"); [ -n "$msg" ] || msg=-
    v=$(classify "$rc" "$to" "$msg")
    cmp=none
    case "$v" in accept|error) cmp=verdict;; esac
    if [ -f "$HERE/.unsignable" ] && grep -qx "$name" "$HERE/.unsignable"; then cmp=none; fi
    echo "CASE $name rc=$rc verdict=$v cmp=$cmp msg=$msg"
  done
}

verdicts() {
  sed -n 's/^CASE \([^ ]*\) .*verdict=\([a-z]*\) cmp=\([a-z]*\) .*/\1 \2 \3/p' "$1"
}

run_all 2>/dev/null > "$WORK/current.txt"
cat "$WORK/current.txt"

if [ "$MODE" = check ]; then
  GOLDEN=$HERE/C37-probe.host.txt
  VARIANTS=$HERE/C37-variants.txt
  verdicts "$GOLDEN" > "$WORK/g.txt"
  verdicts "$WORK/current.txt" > "$WORK/c.txt"
  if [ -f "$VARIANTS" ]; then cp "$VARIANTS" "$WORK/v.txt"; else : > "$WORK/v.txt"; fi
  awk -v vf="$WORK/v.txt" '
    BEGIN { while ((getline l < vf) > 0) { split(l, f, " "); vh[f[1]]=f[2]; vg[f[1]]=f[3] } }
    NR==FNR { skip[$1] = ($3 == "none"); h[$1]=$2; next }
    {
      if (skip[$1]) { print "UNCOMPARED " $1 " host=" h[$1] " guest=" $2; next }
      if (h[$1] == $2) { print "VERDICT " $1 " OK " $2; next }
      if (($1 in vh) && (vh[$1] == h[$1]) && (vg[$1] == $2)) { print "VARIANT " $1 " host=" h[$1] " guest=" $2; next }
      print "VERDICT " $1 " DIFF host=" h[$1] " guest=" $2; bad++
    }
    END { print "C37-CHECK-COUNT " bad+0 }' "$WORK/g.txt" "$WORK/c.txt" > "$WORK/vout.txt"
  grep -v '^C37-CHECK-COUNT' "$WORK/vout.txt"
  awk -v vf="$WORK/v.txt" '
    BEGIN { while ((getline l < vf) > 0) { split(l, f, " "); if (f[1] !~ /^#/) variant[f[1]]=1 } }
    {k=$2; c=$4; sub(/^cmp=/,"",c); sub(/^CASE [^ ]* /,"",$0)} FNR==NR{if(c!="verdict")skip[k]=1; h[k]=$0; next}{if(!skip[k] && !(k in variant) && h[k]!=$0) print "MSGDIFF " k " host=[" h[k] "] guest=[" $0 "]"}' "$GOLDEN" "$WORK/current.txt"
  bad=$(sed -n 's/^C37-CHECK-COUNT //p' "$WORK/vout.txt")
  if [ "$bad" -eq 0 ]; then echo "C37-CHECK-END PASS"; else echo "C37-CHECK-END FAIL $bad"; fi
fi
