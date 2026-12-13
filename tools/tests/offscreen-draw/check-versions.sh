#!/bin/sh
set -u
SDK=${1:-$(xcrun --show-sdk-path 2>/dev/null)}
SYSROOT=${2:-../build/sysroot-arm64}
fail=0
for fw in CoreGraphics CoreText ImageIO AppKit; do
  tbd="$SDK/System/Library/Frameworks/$fw.framework/$fw.tbd"
  cur=$(awk '/^current-version:/{print $2; exit}' "$tbd")
  cmpv=$(awk '/^compatibility-version:/{print $2; exit}' "$tbd")
  [ -n "$cur" ] || cur=1.0.0
  [ -n "$cmpv" ] || cmpv=1.0.0
  case "$cur" in *.*.*) ;; *.*) cur="$cur.0" ;; *) cur="$cur.0.0" ;; esac
  case "$cmpv" in *.*.*) ;; *.*) cmpv="$cmpv.0" ;; *) cmpv="$cmpv.0.0" ;; esac
  verdir=A; [ "$fw" = AppKit ] && verdir=C
  bin="$SYSROOT/System/Library/Frameworks/$fw.framework/Versions/$verdir/$fw"
  if [ ! -f "$bin" ]; then echo "FAIL $fw missing $bin"; fail=1; continue; fi
  id=$(otool -D "$bin" 2>/dev/null | sed -n 2p)
  lc=$(otool -l "$bin" 2>/dev/null)
  bcur=$(printf '%s\n' "$lc" | awk '/current version/{print $3; exit}')
  bcmp=$(printf '%s\n' "$lc" | awk '/compatibility version/{print $3; exit}')
  ok=OK; { [ "$bcur" = "$cur" ] && [ "$bcmp" = "$cmpv" ]; } || ok=FAIL
  printf '%s %s cur=%s compat=%s id=%s\n' "$ok" "$fw" "$bcur" "$bcmp" "$id"
  [ "$ok" = OK ] || fail=1
  case "$id" in *"/Versions/$verdir/$fw") : ;; *) echo "FAIL $fw install_name dir != $verdir"; fail=1;; esac
done
cur=$(readlink ../build/sysroot-arm64/System/Library/Frameworks/AppKit.framework/Versions/Current 2>/dev/null || true)
echo "AppKit Versions/Current -> $cur"
[ "$cur" = C ] || fail=1
echo "CHECK-VERSIONS $([ $fail = 0 ] && echo PASS || echo FAIL)"
exit $fail
