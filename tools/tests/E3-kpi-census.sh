#!/bin/bash
# E3 step 2: census of the KPI bundles Apple's XNU 10.15.6 (xnu-6153.141.1)
# defines against the KPI exports our *built* kernel actually provides.
#
# Sources of truth (all Apple open source, APSL; no reverse engineering):
#   Apple: xnu-6153.141.1/config/<Name>.exports
#   Apple: xnu-6153.141.1/config/<Name>.x86_64.exports
#   Apple: xnu-6153.141.1/san/Kasan_kasan.exports
#   Apple: xnu-6153.141.1/config/System.kext/PlugIns/<Name>.kext/Info.plist
#   Apple: xnu-6153.141.1/config/MasterVersion
# Set XNU_REF to the read-only clone, or work from $RT/research/xnu-10.15.6.
# The host Mac is Apple Silicon on macOS 26: it has no x86_64 kernel to probe,
# so the committed tools/tests/E3-kpi-census.host.txt is an expected-values
# file whose every check cites its Apple source line (sprint 12 COMMON.md §6).
#
# Per bundle we expand Apple's export specs (both sides of `a:b` aliases and
# `*` patterns matched against our built kernel's global symbols), then check
# each name against the built <Name>.symbolset and the built kernel.  `extra`
# counts our symbolset entries Apple does not list (ravyn's spelled-out
# wildcards); they are reported, never treated as missing.
#
# Usage: E3-kpi-census.sh [--list|--check]
#   --list   print every Apple export spec symbol with PRESENT/MISSING
#   --check  compare with tools/tests/E3-kpi-census.host.txt per check:
#            APPLE/PLIST facts must match, no new GAP lines, no bad-count
#            regression.  Prints PASS or each specific difference.
set -u
# sort(1) and python's sorted() must agree for comm/grep on mangled names.
export LC_ALL=C
HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ROOT=$(CDPATH= cd -- "$HERE/../.." && pwd)
RT=$(CDPATH= cd -- "$ROOT/../../.." && pwd)
REF=${XNU_REF:-}
if [ -z "$REF" ]; then
  for c in "$ROOT/../research/xnu-10.15.6" "$RT/research/xnu-10.15.6" \
           "$ROOT/../../research/xnu-10.15.6"; do
    [ -d "$c/config" ] && { REF=$c; break; }
  done
  REF=${REF:-$ROOT/../research/xnu-10.15.6}
fi
BUILD=${E3_BUILD:-$ROOT/../build}
KOBJ="$BUILD$ROOT/Kernel/xnu/RELEASE_X86_64"
KERN=${E3_KERNEL:-$KOBJ/kernel}
ARCH=${E3_ARCH:-x86_64}
EXPECT=${E3_EXPECT:-$ROOT/tools/tests/E3-kpi-census.host.txt}
SYSROOT_C="$BUILD/sysroot"
# Lane A8: E3_ARCH=arm64 censuses the arm64 kernel object + sysroot-arm64
# against Apple's *.arm64.exports and the arm64 expected-values file.
if [ "$ARCH" = arm64 ]; then
  KOBJ=${E3_ARM64_KOBJ:-$ROOT/out/arm64-xnu/RELEASE_ARM64_BCM2837}
  KERN=${E3_KERNEL:-$KOBJ/kernel.release.bcm2837}
  [ -n "${E3_EXPECT:-}" ] || EXPECT=$ROOT/tools/tests/E3-kpi-census.arm64.host.txt
  SYSROOT_C="$BUILD/sysroot-arm64"
fi
CHECK=0
LIST=0
case "${1:-}" in
  --check) CHECK=1;;
  --list) LIST=1;;     # print every Apple symbol with PRESENT/MISSING
esac

fail() { echo "E3-kpi-census: FAIL $*"; exit 1; }
[ -d "$REF/config" ] || fail "no Apple reference at $REF/config (set XNU_REF)"
[ -f "$KERN" ] || fail "no built kernel at $KERN"

# bundle-id -> exports base name; Kasan's export file lives in san/, not config/.
BUNDLES=(
  "com.apple.kpi.bsd:BSDKernel:"
  "com.apple.kpi.iokit:IOKit:"
  "com.apple.kpi.libkern:Libkern:"
  "com.apple.kpi.mach:Mach:"
  "com.apple.kpi.dsep:MACFramework:"
  "com.apple.kpi.private:Private:"
  "com.apple.kpi.unsupported:Unsupported:"
  "com.apple.kpi.kasan:Kasan:san/Kasan_kasan.exports"
)

tmp=$(mktemp -d "${TMPDIR:-/tmp}/E3kpicensus.XXXXXX") || fail "mktemp"
trap 'rm -rf "$tmp"' EXIT
nm -gU "$KERN" 2>/dev/null | awk '{print $NF}' | sort -u > "$tmp/kern"
mver=$(head -1 "$REF/config/MasterVersion" | tr -d '[:space:]')
omver=$(head -1 "$ROOT/Kernel/xnu/config/MasterVersion" | tr -d '[:space:]')

# Exports specs: drop comments/blanks, split aliases into both symbol names.
specs() {
  sed -e 's/[[:space:]]*#.*$//' -e 's/^[[:space:]]*//' -e 's/[[:space:]]*$//' |
  awk 'NF' |
  awk -F: '{ if (NF==2) { print $1; print $2 } else { print $1 } }' |
  sed -e 's/^[[:space:]]*//' -e 's/[[:space:]]*$//' |
  sort -u
}

: > "$tmp/report"
: > "$tmp/gaps"
total_apple=0
total_missing=0
total_ver=0
total_extra=0
total_unmatched=0

for entry in "${BUNDLES[@]}"; do
  IFS=: read -r bid base special <<EOF
$entry
EOF
  if [ -n "$special" ]; then
    af="$REF/$special"; of="$ROOT/Kernel/xnu/$special"
    asrc="$special"; asrc2=""
  else
    af="$REF/config/$base.exports"
    ax="$REF/config/$base.$ARCH.exports"
    of="$ROOT/Kernel/xnu/config/$base.exports"
    ox="$ROOT/Kernel/xnu/config/$base.$ARCH.exports"
    asrc="config/$base.exports"; asrc2="config/$base.$ARCH.exports"
  fi
  for f in "$af" "$of"; do [ -f "$f" ] || fail "no exports file $f"; done
  if [ -z "$special" ]; then
    for f in "$ax" "$ox"; do [ -f "$f" ] || fail "no exports file $f"; done
  fi
  setf="$KOBJ/$base.symbolset"
  [ -f "$setf" ] || fail "no built symbolset $setf"

  if [ -n "$special" ]; then
    cat "$af" | specs > "$tmp/apple"
    source_label="$asrc"
  else
    cat "$af" "$ax" | specs > "$tmp/apple"
    source_label="$asrc+$asrc2"
  fi
  # Built KPI set: nm of the symbolset kext (U imports and I aliases both use
  # field 2); kernel globals are field $NF of `nm -gU`.
  # An indirect entry `I <alias> (indirect for <target>)` exports both the
  # alias and its target (Apple: config/generate_linker_exports.sh keeps both
  # sides of every `a:b` spec).
  nm -g "$setf" 2>/dev/null |
    awk 'NF>=2 {print $2; if ($3=="(indirect" && NF>=5) {t=$NF; sub(/\)$/, "", t); print t}}' |
    sort -u > "$tmp/set"
  nm -gU "$KERN" 2>/dev/null | awk '{print $NF}' | sort -u > "$tmp/kern"

  # Expand Apple's export specs.  `*` is the only Apple wildcard form here;
  # match it with fnmatch semantics against built kernel globals, so the
  # expected symbol names are observed facts, never invented.
  python3 - "$tmp/apple" "$tmp/kern" "$tmp/cands" "$tmp/unmatched" <<'PY'
import re, sys
specs = [s.strip() for s in open(sys.argv[1]) if s.strip()]
kerns = [s.strip() for s in open(sys.argv[2]) if s.strip()]
cands, unmatched = set(), []
for s in specs:
    if '*' not in s:
        cands.add(s)
        continue
    rx = re.compile(r'\A' + '.*'.join(re.escape(p) for p in s.split('*')) + r'\Z')
    hits = [k for k in kerns if rx.match(k)]
    if hits:
        cands.update(hits)
    else:
        unmatched.append(s)
open(sys.argv[3], 'w').write(''.join(s + '\n' for s in sorted(cands)))
open(sys.argv[4], 'w').write(''.join(s + '\n' for s in sorted(unmatched)))
PY

  n_apple=$(wc -l < "$tmp/apple" | tr -d ' ')
  n_wild=$(grep -c '\*' "$tmp/apple" || true)
  n_cands=$(wc -l < "$tmp/cands" | tr -d ' ')
  # Kasan_kasan.exports is added only for KASAN kernels (Apple: xnu-6153.141.1
  # config/Makefile:53-55, makedefs/MakeInc.def LDFLAGS_KERNEL_EXPORTS_KASAN*).
  # Our default RELEASE kernel is not KASAN, so its Kasan symbolset is empty
  # on Apple's build rules too; record the cause instead of inventing 163 gaps.
  kasan_na=0
  if [ "$base" = "Kasan" ] && ! grep -qxF '___asan_init' "$tmp/kern"; then kasan_na=1; fi
  n_present=0
  if [ "$kasan_na" -eq 0 ]; then
    while IFS= read -r sym; do
      [ -n "$sym" ] || continue
      if grep -qxF "$sym" "$tmp/set"; then
        n_present=$((n_present + 1))
        [ "$LIST" -eq 1 ] && printf 'E3-kpi-census: SYMBOL %s %s PRESENT source=%s\n' "$bid" "$sym" "$source_label"
      else
        kdef=no
        [ "$LIST" -eq 1 ] && printf 'E3-kpi-census: SYMBOL %s %s MISSING source=%s\n' "$bid" "$sym" "$source_label"
        grep -qxF "$sym" "$tmp/kern" && kdef=yes
        printf 'E3-kpi-census: GAP %s %s kernel_def=%s source=%s\n' \
          "$bid" "$sym" "$kdef" "$source_label" >> "$tmp/gaps"
      fi
    done < "$tmp/cands"
  else
    n_present=0
    printf 'E3-kpi-census: N/A %s specs=%s cause=KASAN=0 source=config/Makefile:53-55,san/Kasan_kasan.exports\n' \
      "$bid" "$n_apple" >> "$tmp/report"
  fi
  if [ "$kasan_na" -eq 1 ]; then n_missing=0; else n_missing=$((n_cands - n_present)); fi
  n_extra=$(comm -13 "$tmp/cands" "$tmp/set" | grep -c . || true)
  n_unmatched=$(wc -l < "$tmp/unmatched" | tr -d ' ')

  # Version facts from the Apple and ravyn System.kext plug-in plists.
  ap="$REF/config/System.kext/PlugIns/$base.kext/Info.plist"
  op="$ROOT/Kernel/xnu/config/System.kext/PlugIns/$base.kext/Info.plist"
  plural="none"
  if [ -f "$ap" ] && [ -f "$op" ]; then
    for key in CFBundleIdentifier CFBundleVersion; do
      a=$(awk -v k="$key" '$0 ~ "<key>" k "</key>" {getline; gsub(/.*<string>|<\/string>.*/, ""); print; exit}' "$ap")
      o=$(awk -v k="$key" '$0 ~ "<key>" k "</key>" {getline; gsub(/.*<string>|<\/string>.*/, ""); print; exit}' "$op")
      [ "$a" = "$o" ] || plural="MISMATCH:$key:ours=$o:apple=$a"
    done
  else
    plural="NO-PLIST"
  fi
  aver=$(awk '/<key>CFBundleVersion<\/key>/{getline;gsub(/.*<string>|<\/string>.*/,"");print;exit}' "$ap" 2>/dev/null)
  over=$(awk '/<key>CFBundleVersion<\/key>/{getline;gsub(/.*<string>|<\/string>.*/,"");print;exit}' "$op" 2>/dev/null)
  [ "$plural" = "none" ] || total_ver=$((total_ver + 1))

  printf 'E3-kpi-census: APPLE %s specs=%s wildcards=%s source=%s\n' \
    "$bid" "$n_apple" "$n_wild" "$source_label" >> "$tmp/report"
  printf 'E3-kpi-census: PLIST %s ours=%s apple=%s status=%s source=config/System.kext/PlugIns/%s.kext/Info.plist\n' \
    "$bid" "$over" "$aver" "$plural" "$base" >> "$tmp/report"
  # NEWVERS substitutes MasterVersion for ###KERNEL_VERSION_LONG### at install
  # (Apple: config/Makefile:119-123).  Compare the installed plist to that.
  ip="$SYSROOT_C/System/Library/Extensions/System.kext/PlugIns/$base.kext/Info.plist"
  iver="MISSING"
  [ -f "$ip" ] && iver=$(awk '/<key>CFBundleVersion<\/key>/{getline;gsub(/.*<string>|<\/string>.*/,"");print;exit}' "$ip")
  istat=OK
  if [ "$iver" != "$mver" ] && [ "$iver" != "$omver" ]; then
    istat=MISMATCH; total_ver=$((total_ver + 1))
  fi
  printf 'E3-kpi-census: PLIST-INSTALLED %s ours=%s apple_expected=%s status=%s source=config/System.kext/PlugIns/%s.kext/Info.plist,config/Makefile:119-123\n' \
    "$bid" "$iver" "$mver" "$istat" "$base" >> "$tmp/report"
  printf 'E3-kpi-census: BUNDLE %s symbols=%s built_present=%s missing=%s extra=%s unmatched_wildcards=%s version=%s kpi_status=%s\n' \
    "$bid" "$n_cands" "$n_present" "$n_missing" "$n_extra" "$n_unmatched" \
    "$( [ "$plural" = none ] && echo OK || echo MISMATCH )" \
    "$( [ "$kasan_na" -eq 1 ] && echo N/A || echo OK )" >> "$tmp/report"
  total_apple=$((total_apple + n_apple))
  total_missing=$((total_missing + n_missing))
  total_extra=$((total_extra + n_extra))
  total_unmatched=$((total_unmatched + n_unmatched))
done

hv=$(sysctl -n kern.osrelease 2>/dev/null || true)
mstat=OK
if [ "$mver" != "$omver" ]; then
  if [ -n "$hv" ] && [ "$hv" = "$omver" ]; then
    mstat=IDENTITY
  else
    mstat=MISMATCH; total_ver=$((total_ver + 1))
  fi
fi
printf 'E3-kpi-census: MASTER ours=%s apple=%s status=%s source=config/MasterVersion\n' \
  "$omver" "$mver" "$mstat" >> "$tmp/report"
printf 'E3-kpi-census: TOTAL bundles=%s apple_specs=%s missing=%s extra=%s unmatched_wildcards=%s version_mismatch=%s kernel=%s\n' \
  "${#BUNDLES[@]}" "$total_apple" "$total_missing" "$total_extra" \
  "$total_unmatched" "$total_ver" "$(basename "$KERN")" >> "$tmp/report"
cat "$tmp/report" "$tmp/gaps"

if [ "$CHECK" -eq 1 ]; then
  [ -f "$EXPECT" ] || fail "no expected-values file $EXPECT"
  # Per-check comparison: APPLE/PLIST/MASTER facts and version status are
  # fixed; gap sets may only shrink; bad counts may only fall.
  python3 - "$EXPECT" "$tmp/report" "$tmp/gaps" <<'PY'
import sys
pfx = 'E3-kpi-census: '

def read(path):
    return [l.rstrip('\n') for l in open(path) if l.startswith(pfx)]

def facts(lines, kinds):
    out = {}
    for l in lines:
        parts = l.split()
        if len(parts) > 1 and parts[1] in kinds:
            out[l] = out.get(l, 0) + 1
    return out

def name_of(l):
    f = fields(l)
    return f.get('bundle') or (l.split()[2] if len(l.split()) > 2 else '')

def fields(l):
    return dict(tok.split('=', 1) for tok in l.split() if '=' in tok)

exp, cur, gaps = read(sys.argv[1]), read(sys.argv[2]), read(sys.argv[3])
ef = facts(exp, ('APPLE', 'PLIST', 'PLIST-INSTALLED', 'N/A', 'MASTER'))
cf = facts(cur, ('APPLE', 'PLIST', 'PLIST-INSTALLED', 'N/A', 'MASTER'))
bad = []
for l in sorted(set(ef) | set(cf)):
    if ef.get(l, 0) != cf.get(l, 0):
        bad.append('FACT ' + l)
eg = set(l for l in exp if ' GAP ' in l)
cg = set(l for l in gaps if ' GAP ' in l)
for l in sorted(cg - eg):
    bad.append('NEW-GAP ' + l)
for kind, keys in (('BUNDLE', ('missing', 'version', 'kpi_status', 'unmatched_wildcards')),
                   ('TOTAL', ('missing', 'version_mismatch', 'unmatched_wildcards'))):
    eb = {name_of(l): fields(l) for l in exp if ' ' + kind + ' ' in l}
    cb = {name_of(l): fields(l) for l in cur if ' ' + kind + ' ' in l}
    for name in sorted(set(eb) | set(cb)):
        for k in keys:
            a, b = eb.get(name, {}).get(k), cb.get(name, {}).get(k)
            if a is None or b is None:
                if a != b:
                    bad.append('%s %s %s expected=%s current=%s' % (kind, name, k, a, b))
                continue
            if k == 'version':
                if a != b:
                    bad.append('%s %s %s expected=%s current=%s' % (kind, name, k, a, b))
            else:
                try:
                    if int(b) > int(a):
                        bad.append('%s %s %s REGRESSED expected=%s current=%s' % (kind, name, k, a, b))
                except ValueError:
                    if a != b:
                        bad.append('%s %s %s expected=%s current=%s' % (kind, name, k, a, b))
if bad:
    for l in bad[:30]:
        print('E3-kpi-census: DIFF ' + l)
    print('E3-kpi-census: FAIL %d per-check differences' % len(bad))
    sys.exit(1)
print('E3-kpi-census: CHECK-PASS APPLE/PLIST/MASTER facts identical, no new gaps, no bad-count regression')
PY
  rc=$?
  [ "$rc" -eq 0 ] || exit "$rc"
fi

if [ "$total_missing" -eq 0 ] && [ "$total_ver" -eq 0 ] && [ "$total_unmatched" -eq 0 ]; then
  echo "E3-kpi-census: PASS (every Apple export spec is present in the built KPI)"
else
  echo "E3-kpi-census: REPORT missing=$total_missing version_mismatch=$total_ver unmatched_wildcards=$total_unmatched (GAP lines above name each cause)"
fi
