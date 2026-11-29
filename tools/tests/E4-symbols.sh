#!/bin/bash
# E4 host-side gate: every configured kext's undefined symbols must resolve
# against the built kernel + KPI symbol sets + built kexts.  Mirrors the
# resolution set of tools/tests/D2-kpi-kexts.sh.  No bootslot needed; catches
# header/SDK gaps (like IOHIDDevice symbols missing from the in-tree family)
# before spending a boot.  Prints per-kext counts, PASS or a specific reason.
set -u
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
RT=$(CDPATH= cd -- "$ROOT/../../.." && pwd)
BUILD=${E4_BUILD:-$ROOT/../build}
TC=$BUILD/Developer/Platforms/ravynOS.platform/Developer/Toolchains/Default.xctoolchain/usr/bin
KOBJ=$BUILD/Users/ariya/Documents/ravyn-os-test/ravynos/Kernel/xnu/RELEASE_X86_64
KEXTBUILD=$RT/wt/E4/kexts-build
CONF=$ROOT/tools/kexts/kexts.conf
OUT=$ROOT/tools/tests/E4-symbols.host.txt

fail() { echo "E4-symbols: FAIL $*"; exit 1; }
[ -f "$KOBJ/kernel" ] || fail "no kernel at $KOBJ/kernel"
tmp=$(mktemp -d "${TMPDIR:-/tmp}/E4sym.XXXXXX") || fail "mktemp"
trap 'rm -rf "$tmp"' EXIT

{ "$TC/nm" -gU "$KOBJ/kernel" 2>/dev/null | awk '{print $NF}'
  for s in "$KOBJ"/*.symbolset; do [ -f "$s" ] && "$TC/nm" -gU "$s" 2>/dev/null | awk '{print $NF}'; done
  find "$BUILD/Users/ariya/Documents/ravyn-os-test/ravynos/Kernel/Extensions" \
       "$BUILD/sysroot/System/Library/Extensions" -type f -path '*.kext/Contents/MacOS/*' 2>/dev/null |
  while IFS= read -r k; do "$TC/nm" -gU "$k" 2>/dev/null | awk '{print $NF}'; done
} | sort -u > "$tmp/avail"

: > "$tmp/report"
total=0
while IFS='|' read -r name repo tag bid bver cls subdir plist srcs || [ -n "$name" ]; do
  case "$name" in ''|\#*) continue ;; esac
  k="$KEXTBUILD/$name/$name.kext/Contents/MacOS/$name"
  [ -f "$k" ] || { echo "E4-symbols: NO-BINARY $name (run tools/kexts/build.sh)"; total=$((total+1)); continue; }
  "$TC/nm" -u "$k" 2>/dev/null | awk '{print $NF}' | sort -u > "$tmp/u"
  comm -23 "$tmp/u" "$tmp/avail" > "$tmp/miss"
  n=$(wc -l < "$tmp/miss" | tr -d ' ')
  total=$((total + n))
  printf 'E4-symbols: %-24s undefined=%-4s unresolved=%s\n' \
    "$name" "$(wc -l < "$tmp/u" | tr -d ' ')" "$n" | tee -a "$tmp/report"
  [ "$n" -gt 0 ] && sed 's/^/    unresolved: /' "$tmp/miss" | head -10 | tee -a "$tmp/report"
done < "$CONF"

cp "$tmp/report" "$OUT"
echo "E4-symbols: total_unresolved=$total (expected-values: $OUT)"
[ "$total" -eq 0 ] || fail "unresolved=$total"
echo "E4-symbols: PASS"
